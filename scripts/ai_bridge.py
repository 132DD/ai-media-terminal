#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
通用多厂商 AI 模型服务适配桥接器 (仅使用 Python 3 标准库，兼容 Ubuntu 16.04+ Python 3.5+)
支持协议:
  - openai_compat : OpenAI Chat Completions 兼容接口 (/chat/completions)
  - gemini        : Google Gemini generateContent 接口
  - anthropic     : Anthropic Messages API (/v1/messages)
  - local_only    : 强制本地规则降级
"""

import json
import os
import re
import ssl
import sys
import urllib.error
import urllib.request


def load_config(cfg_path):
    if not os.path.exists(cfg_path):
        return {"enabled": False, "provider": "local_only", "timeout_sec": 12}
    with open(cfg_path, "r", encoding="utf-8") as f:
        return json.load(f)


def resolve_api_key(cfg):
    env_name = cfg.get("api_key_env") or "DEEPSEEK_API_KEY"
    for name in (env_name, "DEEPSEEK_API_KEY", "AI_API_KEY"):
        if name:
            val = os.environ.get(name, "").strip()
            if val:
                return val
    return (cfg.get("api_key") or "").strip()


def extract_json_block(text):
    text = text.strip()
    # Try direct parse
    try:
        return json.loads(text)
    except Exception:
        pass
    # Try ```json ... ``` fence
    m = re.search(r"```(?:json)?\s*(\{.*?\})\s*```", text, re.S)
    if m:
        try:
            return json.loads(m.group(1))
        except Exception:
            pass
    # Try outermost {...}
    s = text.find("{")
    e = text.rfind("}")
    if s != -1 and e > s:
        try:
            return json.loads(text[s : e + 1])
        except Exception:
            pass
    return None


def call_http_json(url, headers, payload, timeout_sec):
    data = json.dumps(payload, ensure_ascii=False).encode("utf-8")
    req_headers = dict(headers)
    req_headers.setdefault("User-Agent", "AI-Media-Terminal/1.0")
    req = urllib.request.Request(url, data=data, headers=req_headers, method="POST")
    ctx = ssl.create_default_context()
    with urllib.request.urlopen(req, timeout=timeout_sec, context=ctx) as resp:
        raw = resp.read().decode("utf-8", errors="replace")
        return json.loads(raw)


def invoke_provider(cfg, api_key, system_prompt, user_prompt):
    provider = (cfg.get("provider") or "openai_compat").lower()
    base_url = (cfg.get("base_url") or "").rstrip("/")
    model = cfg.get("model") or ""
    timeout_sec = int(cfg.get("timeout_sec") or 20)
    if not base_url or not model:
        raise ValueError("base_url 或 model 未配置")

    if provider == "openai_compat":
        url = base_url if base_url.endswith("/chat/completions") else (base_url + "/chat/completions")
        headers = {
            "Content-Type": "application/json",
            "Authorization": "Bearer " + api_key,
        }
        payload = {
            "model": model,
            "temperature": 0.4,
            "messages": [
                {"role": "system", "content": system_prompt},
                {"role": "user", "content": user_prompt},
            ],
        }
        if cfg.get("json_mode", False):
            payload["response_format"] = {"type": "json_object"}
            try:
                resp = call_http_json(url, headers, payload, timeout_sec)
                return resp["choices"][0]["message"]["content"]
            except urllib.error.HTTPError as e:
                if e.code == 400:
                    payload.pop("response_format", None)
                else:
                    raise
        resp = call_http_json(url, headers, payload, timeout_sec)
        return resp["choices"][0]["message"]["content"]

    elif provider == "gemini":
        if ":generateContent" in base_url:
            url = base_url
        else:
            url = "%s/models/%s:generateContent?key=%s" % (base_url, model, api_key)
        headers = {"Content-Type": "application/json"}
        payload = {
            "contents": [{"parts": [{"text": system_prompt + "\n\n" + user_prompt}]}],
            "generationConfig": {"temperature": 0.4, "responseMimeType": "application/json"},
        }
        resp = call_http_json(url, headers, payload, timeout_sec)
        return resp["candidates"][0]["content"]["parts"][0]["text"]

    elif provider == "anthropic":
        url = base_url if base_url.endswith("/messages") else (base_url + "/messages")
        headers = {
            "Content-Type": "application/json",
            "x-api-key": api_key,
            "anthropic-version": "2023-06-01",
        }
        payload = {
            "model": model,
            "max_tokens": 1024,
            "system": system_prompt,
            "messages": [{"role": "user", "content": user_prompt}],
        }
        resp = call_http_json(url, headers, payload, timeout_sec)
        return resp["content"][0]["text"]

    else:
        raise ValueError("不支持的 provider: " + provider)


def validate_track_ids(ids, catalog_map):
    valid = []
    seen = set()
    for tid in ids or []:
        tid_s = str(tid).strip()
        if tid_s in catalog_map and tid_s not in seen:
            valid.append(tid_s)
            seen.add(tid_s)
    return valid


def main():
    if len(sys.argv) < 4:
        sys.stderr.write("Usage: ai_bridge.py <config_json> <request_json> <output_json>\n")
        sys.exit(2)

    cfg_path, req_path, out_path = sys.argv[1], sys.argv[2], sys.argv[3]
    cfg = load_config(cfg_path)
    with open(req_path, "r", encoding="utf-8") as rf:
        req = json.load(rf)

    task = req.get("task", "taste_analysis")
    catalog = req.get("catalog", [])
    catalog_map = {c["id"]: c for c in catalog if "id" in c}

    api_key = resolve_api_key(cfg)
    enabled = bool(cfg.get("enabled", False)) and (cfg.get("provider", "local_only") != "local_only")

    result = {
        "task": task,
        "mode": "local_fallback",
        "reason": "",
        "summary": "",
        "track_ids": [],
        "track_reasons": {},
        "dj_intro": "",
        "warning": "",
    }

    if not enabled:
        result["reason"] = "AI 未配置或未启用（当前使用本地规则引擎）"
        with open(out_path, "w", encoding="utf-8") as wf:
            json.dump(result, wf, ensure_ascii=False, indent=2)
        return

    if not api_key:
        result["reason"] = "未检测到 API 凭据（请配置环境变量或 config/ai_config.json）"
        with open(out_path, "w", encoding="utf-8") as wf:
            json.dump(result, wf, ensure_ascii=False, indent=2)
        return

    sys_prompt = (
        "你是嵌入式AI多媒体终端的音乐个性化助手。"
        "你必须严格基于提供的真实统计数据和本地曲库JSON回答，绝不能编造不存在的歌曲ID、曲名或时长。"
        "如果用户条件在当前曲库中无法完全满足，必须在 warning 字段中如实说明实际差距。"
        "请只输出严格合法的 JSON 对象，包含字段: "
        "summary (中文简明分析/总结，不超过180字), "
        "track_ids (字符串数组，只能从提供曲库的 id 中挑选), "
        "track_reasons (对象，key为选中的id，value为15~30字中文理由), "
        "dj_intro (中文AI DJ导语，不超过90字), "
        "warning (如完全满足为空字符串，否则说明限制)。"
    )
    user_prompt = json.dumps(req, ensure_ascii=False)

    try:
        raw_text = invoke_provider(cfg, api_key, sys_prompt, user_prompt)
        parsed = extract_json_block(raw_text)
        if not parsed or not isinstance(parsed, dict):
            raise ValueError("模型返回内容无法解析为合法 JSON")

        valid_ids = validate_track_ids(parsed.get("track_ids", []), catalog_map)
        raw_reasons = parsed.get("track_reasons") or {}
        clean_reasons = {k: str(raw_reasons[k]) for k in valid_ids if k in raw_reasons}

        result["mode"] = "ai_real"
        result["reason"] = "AI 已接通 (%s / %s)" % (cfg.get("provider"), cfg.get("model"))
        result["summary"] = str(parsed.get("summary") or "").strip()
        result["track_ids"] = valid_ids
        result["track_reasons"] = clean_reasons
        result["dj_intro"] = str(parsed.get("dj_intro") or "").strip()
        result["warning"] = str(parsed.get("warning") or "").strip()
    except urllib.error.HTTPError as e:
        result["mode"] = "local_fallback"
        result["reason"] = "AI 接口 HTTP 错误 (%s)，已降级为本地规则" % e.code
    except urllib.error.URLError as e:
        result["mode"] = "local_fallback"
        result["reason"] = "网络不可达或超时 (%s)，已降级为本地规则" % e.reason
    except Exception as e:
        result["mode"] = "local_fallback"
        result["reason"] = "AI 调用异常 (%s)，已降级为本地规则" % str(e)

    with open(out_path, "w", encoding="utf-8") as wf:
        json.dump(result, wf, ensure_ascii=False, indent=2)


if __name__ == "__main__":
    main()

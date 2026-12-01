#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
生成真实内容各异、可独立验证的内置示例多媒体素材（严禁同一文件改名凑数）:
1. 6 张不同主题 800x480 24位 BMP 相册图片 (assets/photos/)
2. 24 首不同风格/旋律/节奏/时长 WAV 曲目 + 对应带时间戳 LRC 歌词 + catalog.json (media/music/)
3. 3 个不同内容 MJPEG+PCM AVI 视频 (media/video/)
所有素材均明确标为 source: "builtin_demo"
"""

import hashlib
import io
import json
import math
import os
import struct
import wave
from PIL import Image, ImageDraw, ImageFont


FONT_PATH = "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"


def get_font(sz):
    for p, idx in [(FONT_PATH, 2), ("/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf", 0)]:
        if os.path.exists(p):
            try:
                return ImageFont.truetype(p, sz, index=idx)
            except Exception:
                pass
    return ImageFont.load_default()


def save_bmp_24(img, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.convert("RGB").save(path, format="BMP")


def draw_gradient(img, c_top, c_bot):
    w, h = img.size
    draw = ImageDraw.Draw(img)
    for y in range(h):
        t = y / float(max(1, h - 1))
        r = int(c_top[0] * (1 - t) + c_bot[0] * t)
        g = int(c_top[1] * (1 - t) + c_bot[1] * t)
        b = int(c_top[2] * (1 - t) + c_bot[2] * t)
        draw.line([(0, y), (w, y)], fill=(r, g, b))


def generate_photos(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    f_big = get_font(34)
    f_sub = get_font(18)
    specs = [
        ("01_campus_autumn.bmp", "校园回忆 · 银杏大道", "Campus Autumn · 示例图片 1", (255, 198, 120), (88, 54, 42), "campus"),
        ("02_coastal_trip.bmp", "海滨旅行 · 蓝湾日落", "Coastal Trip · 示例图片 2", (70, 165, 235), (22, 58, 108), "coast"),
        ("03_city_night.bmp", "城市夜景 · 霓虹天际", "City Night · 示例图片 3", (18, 22, 48), (44, 24, 72), "night"),
        ("04_coffee_daily.bmp", "日常时光 · 午后书桌", "Daily Coffee · 示例图片 4", (236, 220, 198), (120, 88, 66), "daily"),
        ("05_neon_party.bmp", "活力聚会 · 律动光影", "Neon Party · 示例图片 5", (52, 16, 84), (168, 36, 98), "party"),
        ("06_mountain_dawn.bmp", "晨曦山岚 · 云海微光", "Mountain Dawn · 示例图片 6", (128, 178, 220), (242, 172, 130), "dawn"),
    ]
    manifest = []
    for fname, title, subtitle, c1, c2, kind in specs:
        img = Image.new("RGB", (800, 480))
        draw_gradient(img, c1, c2)
        d = ImageDraw.Draw(img)

        if kind == "campus":
            # Sun + campus buildings + golden ginkgo leaves
            d.ellipse([590, 50, 710, 170], fill=(255, 228, 130))
            d.rectangle([0, 340, 800, 480], fill=(92, 66, 46))
            for bx, bw, bh in [(60, 120, 140), (200, 160, 180), (410, 130, 130)]:
                d.rectangle([bx, 340 - bh, bx + bw, 340], fill=(122, 82, 62))
                for wy in range(340 - bh + 20, 325, 28):
                    for wx in range(bx + 15, bx + bw - 15, 28):
                        d.rectangle([wx, wy, wx + 14, wy + 16], fill=(250, 218, 132))
            for i in range(42):
                lx = (i * 73 + 25) % 770
                ly = 120 + (i * 47) % 290
                d.ellipse([lx, ly, lx + 14, ly + 9], fill=(248, 196, 52))
        elif kind == "coast":
            d.ellipse([330, 160, 470, 300], fill=(255, 210, 110))
            d.rectangle([0, 270, 800, 480], fill=(20, 96, 152))
            for wy in range(285, 470, 22):
                for wx in range((wy * 3) % 40, 800, 75):
                    d.arc([wx, wy, wx + 55, wy + 16], 0, 180, fill=(175, 225, 250))
            d.polygon([(140, 270), (195, 195), (210, 270)], fill=(250, 250, 250))
            d.polygon([(115, 270), (235, 270), (215, 290), (135, 290)], fill=(120, 72, 42))
        elif kind == "night":
            for i in range(60):
                sx = (i * 97 + 13) % 790
                sy = (i * 53 + 11) % 180
                d.rectangle([sx, sy, sx + 2, sy + 2], fill=(235, 240, 255))
            d.ellipse([650, 45, 720, 115], fill=(245, 242, 200))
            heights = [170, 240, 140, 290, 200, 260, 160, 220, 185, 250]
            for idx, bh in enumerate(heights):
                x0 = idx * 80
                d.rectangle([x0 + 4, 480 - bh, x0 + 76, 480], fill=(26, 32, 62))
                for wy in range(480 - bh + 14, 465, 22):
                    for wx in range(x0 + 12, x0 + 68, 18):
                        col = (0, 225, 255) if (wx + wy) % 3 == 0 else ((255, 195, 80) if (wx + wy) % 2 == 0 else (38, 46, 86))
                        d.rectangle([wx, wy, wx + 9, wy + 12], fill=col)
        elif kind == "daily":
            d.rectangle([0, 310, 800, 480], fill=(158, 118, 86))
            d.rectangle([480, 140, 720, 310], fill=(255, 248, 228), outline=(90, 62, 42))
            # Coffee mug
            d.ellipse([240, 255, 360, 295], fill=(245, 242, 236))
            d.rectangle([240, 275, 360, 365], fill=(245, 242, 236))
            d.ellipse([240, 345, 360, 385], fill=(225, 220, 212))
            d.ellipse([252, 263, 348, 287], fill=(110, 66, 38))
            d.arc([345, 288, 392, 342], 270, 90, fill=(245, 242, 236))
            # Notebook
            d.rectangle([80, 325, 220, 420], fill=(252, 250, 240), outline=(140, 120, 100))
            for ly in range(342, 410, 14):
                d.line([95, ly, 205, ly], fill=(195, 205, 218), width=1)
        elif kind == "party":
            for i in range(18):
                cx = (i * 113 + 60) % 740
                cy = (i * 79 + 40) % 360
                r = 28 + (i % 5) * 14
                col = [(255, 72, 160), (64, 220, 255), (255, 210, 64), (140, 255, 130)][i % 4]
                d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=col)
            for bx in range(40, 760, 36):
                bh = 55 + ((bx * 7) % 140)
                col = (90 + (bx % 150), 220 - (bx % 100), 255)
                d.rectangle([bx, 420 - bh, bx + 22, 420], fill=col)
        else:
            # Mountain dawn
            d.ellipse([340, 110, 460, 230], fill=(255, 236, 175))
            d.polygon([(0, 420), (190, 210), (390, 420)], fill=(78, 86, 128))
            d.polygon([(210, 420), (450, 175), (690, 420)], fill=(58, 66, 106))
            d.polygon([(480, 420), (670, 235), (800, 390), (800, 420)], fill=(46, 52, 88))
            d.rectangle([0, 390, 800, 480], fill=(38, 44, 72))

        # Bottom translucent caption card
        d.rectangle([28, 392, 772, 458], fill=(16, 20, 34), outline=(92, 120, 170))
        d.text((46, 400), title, fill=(245, 248, 255), font=f_big)
        d.text((48, 434), subtitle, fill=(170, 198, 235), font=f_sub)

        out_path = os.path.join(out_dir, fname)
        save_bmp_24(img, out_path)
        manifest.append({"file": fname, "title": title, "theme": kind})
    print("Generated %d BMP photos in %s" % (len(manifest), out_dir))


def synth_wave_samples(duration_sec, sr, base_freq, scale_ratios, bpm, timbre, vocal_like):
    n_samples = int(duration_sec * sr)
    beat_sec = 60.0 / bpm
    samples = [0.0] * n_samples
    num_notes = len(scale_ratios)

    for i in range(n_samples):
        t = i / float(sr)
        beat_idx = int(t / beat_sec)
        beat_phase = (t % beat_sec) / beat_sec
        note_ratio = scale_ratios[(beat_idx * 3 + (beat_idx // 4)) % num_notes]
        freq = base_freq * note_ratio

        # Note envelope
        if timbre == "piano":
            env = math.exp(-beat_phase * 3.8)
            val = (0.65 * math.sin(2 * math.pi * freq * t)
                   + 0.25 * math.sin(4 * math.pi * freq * t)
                   + 0.10 * math.sin(6 * math.pi * freq * t)) * env
        elif timbre == "lofi":
            env = min(1.0, beat_phase * 12.0) * math.exp(-beat_phase * 2.2)
            wobble = 1.0 + 0.004 * math.sin(2 * math.pi * 3.5 * t)
            val = (0.70 * math.sin(2 * math.pi * freq * wobble * t)
                   + 0.20 * math.sin(2 * math.pi * (freq * 0.5) * t)) * env
        elif timbre == "guitar":
            env = math.exp(-beat_phase * 4.5)
            val = 0.0
            for h in range(1, 5):
                val += (0.6 / h) * math.sin(2 * math.pi * freq * h * t)
            val *= env
        elif timbre == "synth":
            env = min(1.0, beat_phase * 16.0) * (1.0 - 0.55 * beat_phase)
            saw = 2.0 * ((freq * t) % 1.0) - 1.0
            val = (0.45 * saw + 0.45 * math.sin(2 * math.pi * freq * 0.5 * t)) * env
        elif timbre == "jazz":
            env = math.exp(-beat_phase * 2.6)
            val = (0.55 * math.sin(2 * math.pi * freq * t)
                   + 0.25 * math.sin(2 * math.pi * freq * 1.25 * t)
                   + 0.18 * math.sin(2 * math.pi * freq * 1.5 * t)) * env
        elif timbre == "ambient":
            env = 0.55 + 0.45 * math.sin(math.pi * beat_phase)
            val = (0.60 * math.sin(2 * math.pi * freq * t)
                   + 0.30 * math.sin(2 * math.pi * freq * 1.498 * t)) * env
        else:  # rock / upbeat
            env = math.exp(-beat_phase * 3.0)
            kick = 0.35 * math.exp(-beat_phase * 18.0) * math.sin(2 * math.pi * (95.0 - 45.0 * beat_phase) * t)
            lead = 0.55 * math.tanh(2.0 * math.sin(2 * math.pi * freq * t)) * env
            val = kick + lead

        # Optional vocal-formant-like melody layer
        if vocal_like:
            vib = 1.0 + 0.012 * math.sin(2 * math.pi * 5.2 * t)
            vfreq = freq * 1.5 * vib
            venv = math.sin(math.pi * min(1.0, beat_phase * 1.15))
            val += 0.28 * (math.sin(2 * math.pi * vfreq * t) + 0.4 * math.sin(4 * math.pi * vfreq * t)) * venv

        # Fade in/out 0.2s
        if t < 0.2:
            val *= t / 0.2
        elif t > duration_sec - 0.2:
            val *= max(0.0, (duration_sec - t) / 0.2)

        samples[i] = max(-0.95, min(0.95, val * 0.72))
    return samples


def write_wav_pcm16(path, samples, sr=16000):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    pcm = struct.pack("<%dh" % len(samples), *[int(s * 32760) for s in samples])
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(pcm)


def generate_music_catalog(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    # 24 genuinely distinct tracks across diverse genres, moods, scenes, BPMs, vocal flags, durations
    track_defs = [
        ("T01", "秋叶图书馆", "林屿", "纯音乐", "宁静", "学习/写作业", False, 72, 22, 261.63, [1, 1.122, 1.26, 1.498, 1.682], "piano"),
        ("T02", "雨夜自习室", "ZeroNote", "Lo-Fi", "专注", "学习/写作业", False, 78, 24, 220.00, [1, 1.189, 1.335, 1.498, 1.782], "lofi"),
        ("T03", "银杏树下的风", "南院民谣社", "民谣", "温暖", "校园回忆", True, 88, 25, 293.66, [1, 1.122, 1.26, 1.498, 1.682], "guitar"),
        ("T04", "海风信笺", "苏晴", "流行", "轻快", "旅行", True, 112, 23, 329.63, [1, 1.122, 1.26, 1.335, 1.498, 1.682], "guitar"),
        ("T05", "霓虹脉冲 2049", "K-Wave", "电子", "动感", "聚会/运动", False, 128, 21, 246.94, [1, 1.189, 1.335, 1.498, 1.782], "synth"),
        ("T06", "午夜咖啡杯", "Blue Quartet", "爵士", "慵懒", "日常/夜景", False, 84, 26, 233.08, [1, 1.189, 1.335, 1.414, 1.682], "jazz"),
        ("T07", "星尘航线", "NovaLab", "氛围", "治愈", "夜景/睡前", False, 66, 28, 196.00, [1, 1.122, 1.335, 1.498, 1.682], "ambient"),
        ("T08", "操场晚霞跑道", "北门乐队", "摇滚", "热血", "运动/校园回忆", True, 134, 20, 277.18, [1, 1.189, 1.335, 1.498, 1.782], "rock"),
        ("T09", "竹影清泉", "云山雅集", "国风", "清雅", "学习/日常", False, 74, 24, 293.66, [1, 1.122, 1.26, 1.498, 1.682], "piano"),
        ("T10", "早安煎蛋", "MintDay", "流行", "轻快", "日常", True, 116, 19, 349.23, [1, 1.122, 1.26, 1.498, 1.682], "piano"),
        ("T11", "代码编译夜", "LoFiCat", "Lo-Fi", "专注", "学习/写作业", False, 80, 27, 207.65, [1, 1.189, 1.335, 1.498, 1.782], "lofi"),
        ("T12", "环岛公路", "阿飞", "民谣", "自由", "旅行", True, 102, 24, 261.63, [1, 1.122, 1.26, 1.335, 1.498], "guitar"),
        ("T13", "霓虹天台", "Pulse9", "电子", "酷炫", "夜景/聚会", True, 124, 22, 220.00, [1, 1.189, 1.335, 1.498, 1.782], "synth"),
        ("T14", "小步舞曲变奏", "白键工坊", "纯音乐", "优雅", "学习/日常", False, 92, 23, 311.13, [1, 1.122, 1.26, 1.335, 1.498], "piano"),
        ("T15", "周末旧书店", "Ella", "爵士", "温馨", "日常/校园回忆", True, 90, 25, 246.94, [1, 1.189, 1.335, 1.498, 1.682], "jazz"),
        ("T16", "极速燃脂节拍", "TurboX", "电子", "活力", "运动/聚会", False, 138, 18, 261.63, [1, 1.189, 1.335, 1.498, 1.782], "rock"),
        ("T17", "月落山谷", "SilentHill", "氛围", "宁静", "睡前/旅行", False, 62, 29, 185.00, [1, 1.122, 1.335, 1.498, 1.682], "ambient"),
        ("T18", "毕业季黑板", "拾光合唱团", "民谣", "怀旧", "校园回忆", True, 86, 26, 277.18, [1, 1.122, 1.26, 1.498, 1.682], "guitar"),
        ("T19", "江南微雨", "墨韵堂", "国风", "舒缓", "学习/夜景", False, 70, 25, 246.94, [1, 1.122, 1.26, 1.498, 1.682], "ambient"),
        ("T20", "夏日汽水", "SodaPop", "流行", "欢快", "聚会/旅行", True, 120, 21, 369.99, [1, 1.122, 1.26, 1.498, 1.682], "synth"),
        ("T21", "深夜电台序曲", "MidnightFM", "爵士", "治愈", "夜景/睡前", False, 76, 24, 220.00, [1, 1.189, 1.335, 1.498, 1.682], "jazz"),
        ("T22", "冲刺终点线", "IronBeat", "摇滚", "激昂", "运动", True, 142, 19, 293.66, [1, 1.189, 1.335, 1.498, 1.782], "rock"),
        ("T23", "白噪音钢琴诗", "静思", "纯音乐", "专注", "学习/写作业", False, 68, 30, 233.08, [1, 1.122, 1.26, 1.498, 1.682], "piano"),
        ("T24", "灯火阑珊处", "城南夜行", "氛围", "放松", "夜景/日常", False, 75, 23, 207.65, [1, 1.122, 1.335, 1.498, 1.682], "lofi"),
    ]

    catalog = []
    md5_set = set()
    for idx, td in enumerate(track_defs, 1):
        tid, title, artist, genre, mood, scene, vocal, bpm, dur, f0, scale, timbre = td
        wav_name = "track_%02d.wav" % idx
        lrc_name = "track_%02d.lrc" % idx
        wav_path = os.path.join(out_dir, wav_name)
        lrc_path = os.path.join(out_dir, lrc_name)

        samples = synth_wave_samples(dur, 16000, f0, scale, bpm, timbre, vocal)
        write_wav_pcm16(wav_path, samples, 16000)
        with open(wav_path, "rb") as rf:
            h = hashlib.md5(rf.read()).hexdigest()
        assert h not in md5_set, "Duplicate audio MD5!"
        md5_set.add(h)

        # Write matching timestamped LRC
        lrc_lines = [
            "[00:00.00]%s - %s (内置示例曲目)" % (title, artist),
            "[00:04.00]风格: %s | 氛围: %s | 场景: %s" % (genre, mood, scene),
            "[00:08.50]节拍 %d BPM · %s" % (bpm, "含人声旋律" if vocal else "纯器乐少人声"),
            "[00:13.00]AI 个性化多媒体终端实时音频波形驱动",
            "[00:%02d.00]即将播放完毕，准备记录真实收听统计" % max(15, dur - 4),
        ]
        with open(lrc_path, "w", encoding="utf-8") as lf:
            lf.write("\n".join(lrc_lines) + "\n")

        catalog.append({
            "id": tid,
            "title": title,
            "artist": artist,
            "genre": genre,
            "mood": mood,
            "scene": scene,
            "vocal": vocal,
            "bpm": bpm,
            "duration_sec": dur,
            "file": wav_name,
            "lrc": lrc_name,
            "source": "builtin_demo",
        })

    with open(os.path.join(out_dir, "catalog.json"), "w", encoding="utf-8") as cf:
        json.dump(catalog, cf, ensure_ascii=False, indent=2)
    print("Generated %d unique WAV tracks + LRC + catalog.json in %s" % (len(catalog), out_dir))


def build_mjpeg_avi(out_path, title, subtitle, bg_top, bg_bot, mode, duration_sec=10, fps=10):
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    w, h = 640, 360
    sr = 16000
    n_frames = duration_sec * fps
    sp_frame = sr // fps
    f_big = get_font(30)
    f_sm = get_font(18)

    chunks = []
    index_entries = []
    movi_offset = 4  # relative to 'movi' list payload start

    for fi in range(n_frames):
        t = fi / float(fps)
        img = Image.new("RGB", (w, h))
        draw_gradient(img, bg_top, bg_bot)
        d = ImageDraw.Draw(img)

        if mode == "campus":
            # Moving paper plane & sunbeams
            px = int((fi * 14) % (w + 80)) - 40
            py = int(140 + 35 * math.sin(t * 2.2))
            d.polygon([(px, py), (px + 55, py + 12), (px + 12, py + 24)], fill=(255, 244, 210))
            d.ellipse([490, 40, 570, 120], fill=(255, 216, 110))
            d.rectangle([0, 260, w, h], fill=(75, 56, 42))
        elif mode == "ocean":
            # Animated waves & boat
            bx = int(90 + (fi * 6) % 420)
            by = int(205 + 8 * math.sin(t * 3.0))
            d.ellipse([260, 70, 380, 190], fill=(255, 195, 95))
            d.rectangle([0, 200, w, h], fill=(18, 95, 158))
            d.polygon([(bx, by), (bx + 44, by - 55), (bx + 54, by)], fill=(255, 255, 255))
            d.polygon([(bx - 16, by), (bx + 68, by), (bx + 54, by + 18), (bx - 4, by + 18)], fill=(132, 74, 42))
        else:
            # Neon equalizer bars & rotating ring
            cx, cy = 320, 150
            ang = t * 2.4
            rx = int(cx + 65 * math.cos(ang))
            ry = int(cy + 65 * math.sin(ang))
            d.ellipse([cx - 65, cy - 65, cx + 65, cy + 65], outline=(0, 220, 255))
            d.ellipse([rx - 10, ry - 10, rx + 10, ry + 10], fill=(255, 90, 180))
            for bx in range(40, 600, 32):
                bh = int(35 + 50 * abs(math.sin(t * 3.5 + bx * 0.04)))
                d.rectangle([bx, 270 - bh, bx + 18, 270], fill=(70, 210, 255))

        d.rectangle([20, 286, 620, 344], fill=(15, 18, 30), outline=(95, 145, 215))
        d.text((34, 292), "%s  [%02d:%02d]" % (title, int(t) // 60, int(t) % 60), fill=(245, 248, 255), font=f_big)
        d.text((34, 323), subtitle, fill=(170, 205, 240), font=f_sm)

        buf = io.BytesIO()
        img.save(buf, format="JPEG", quality=82)
        jpg = buf.getvalue()

        # Audio chunk for this frame (16-bit mono PCM)
        base_f = 261.63 if mode == "campus" else (293.66 if mode == "ocean" else 220.0)
        freq = base_f * (1.0 + 0.125 * ((fi // 5) % 4))
        pcm = bytearray()
        for si in range(sp_frame):
            ts = (fi * sp_frame + si) / float(sr)
            v = int(9000 * math.sin(2 * math.pi * freq * ts) * math.exp(-((si % sp_frame) / float(sp_frame)) * 1.5))
            pcm += struct.pack("<h", v)

        # 00dc video chunk
        v_pad = jpg + (b"\x00" if len(jpg) % 2 else b"")
        chunks.append((b"00dc", len(jpg), v_pad))
        index_entries.append((b"00dc", 0x10, movi_offset, len(jpg)))
        movi_offset += 8 + len(v_pad)

        # 01wb audio chunk
        pcm_b = bytes(pcm)
        a_pad = pcm_b + (b"\x00" if len(pcm_b) % 2 else b"")
        chunks.append((b"01wb", len(pcm_b), a_pad))
        index_entries.append((b"01wb", 0x10, movi_offset, len(pcm_b)))
        movi_offset += 8 + len(a_pad)

    # Assemble RIFF AVI
    movi_payload = bytearray()
    for cid, clen, cdata in chunks:
        movi_payload += cid + struct.pack("<I", clen) + cdata

    idx1_payload = bytearray()
    for cid, flags, off, sz in index_entries:
        idx1_payload += cid + struct.pack("<III", flags, off, sz)

    usec_per_frame = int(1000000 / fps)
    avih = struct.pack(
        "<14I",
        usec_per_frame, 300000, 0, 0x10, n_frames, 0, 2, 131072, w, h, 0, 0, 0, 0
    )
    avih_chunk = b"avih" + struct.pack("<I", len(avih)) + avih

    # Video stream header + format
    strh_v = struct.pack(
        "<4s4sIHHIIIIIIIIhhhh",
        b"vids", b"MJPG", 0, 0, 0, 0, 1, fps, 0, n_frames, 131072, 0, 0, 0, 0, w, h
    )
    strf_v = struct.pack("<IIIHHIIIII", 40, w, h, 1, 24, int.from_bytes(b"MJPG", "little"), w * h * 3, 0, 0, 0)
    strl_v_body = b"strl" + b"strh" + struct.pack("<I", len(strh_v)) + strh_v + b"strf" + struct.pack("<I", len(strf_v)) + strf_v
    strl_v = b"LIST" + struct.pack("<I", len(strl_v_body)) + strl_v_body

    # Audio stream header + format
    strh_a = struct.pack(
        "<4s4sIHHIIIIIIIIhhhh",
        b"auds", b"\x01\x00\x00\x00", 0, 0, 0, 0, 1, sr, 0, n_frames * sp_frame, 16384, 0, 2, 0, 0, 0, 0
    )
    strf_a = struct.pack("<HHIIHH", 1, 1, sr, sr * 2, 2, 16)
    strl_a_body = b"strl" + b"strh" + struct.pack("<I", len(strh_a)) + strh_a + b"strf" + struct.pack("<I", len(strf_a)) + strf_a
    strl_a = b"LIST" + struct.pack("<I", len(strl_a_body)) + strl_a_body

    hdrl_body = b"hdrl" + avih_chunk + strl_v + strl_a
    hdrl = b"LIST" + struct.pack("<I", len(hdrl_body)) + hdrl_body
    movi = b"LIST" + struct.pack("<I", 4 + len(movi_payload)) + b"movi" + movi_payload
    idx1 = b"idx1" + struct.pack("<I", len(idx1_payload)) + idx1_payload
    riff_body = b"AVI " + hdrl + movi + idx1

    with open(out_path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", len(riff_body)) + riff_body)
    print("Generated video: %s (%d bytes)" % (out_path, os.path.getsize(out_path)))


def generate_videos(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    build_mjpeg_avi(
        os.path.join(out_dir, "01_campus_reel.avi"),
        "01 校园风光短片", "示例视频 1 (builtin_demo) · 640x360 MJPEG",
        (255, 195, 120), (88, 52, 42), "campus", duration_sec=12, fps=10
    )
    build_mjpeg_avi(
        os.path.join(out_dir, "02_ocean_motion.avi"),
        "02 海滨帆影漫游", "示例视频 2 (builtin_demo) · 640x360 MJPEG",
        (60, 155, 225), (18, 56, 108), "ocean", duration_sec=12, fps=10
    )
    build_mjpeg_avi(
        os.path.join(out_dir, "03_night_lights.avi"),
        "03 城市霓虹律动", "示例视频 3 (builtin_demo) · 640x360 MJPEG",
        (20, 24, 52), (56, 22, 82), "night", duration_sec=12, fps=10
    )


def main():
    base = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    generate_photos(os.path.join(base, "assets", "photos"))
    generate_music_catalog(os.path.join(base, "media", "music"))
    generate_videos(os.path.join(base, "media", "video"))


if __name__ == "__main__":
    main()

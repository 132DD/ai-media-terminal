#include "ai_client.h"

#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static char g_base_dir[256] = ".";
static pthread_mutex_t g_ai_mtx = PTHREAD_MUTEX_INITIALIZER;
static AiResult g_ai_res;
static int g_active_seq = 0;
static int g_loading = 0;

typedef struct {
    int seq;
    char task[32];
    char req_path[300];
    char out_path[300];
    char cfg_path[300];
    char bridge_path[300];
} AiWorkerJob;

static void json_escape(const char *src, char *dst, size_t dst_sz)
{
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 4 < dst_sz; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '\"' || c == '\\') {
            dst[j++] = '\\';
            dst[j++] = (char)c;
        } else if (c == '\n') {
            dst[j++] = '\\';
            dst[j++] = 'n';
        } else if (c == '\r') {
            continue;
        } else if (c < 0x20) {
            dst[j++] = ' ';
        } else {
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
}

/* 简单提取 JSON 字符串字段（仅用于解析受控的 ai_bridge.py 输出） */
static int extract_str_field(const char *json, const char *key, char *out, size_t out_sz)
{
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return -1;
    p += strlen(pat);
    while (*p && (*p == ' ' || *p == ':' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
    if (*p != '\"') return -1;
    p++;
    size_t i = 0;
    while (*p && *p != '\"' && i + 1 < out_sz) {
        if (*p == '\\' && *(p + 1)) {
            p++;
            if (*p == 'n') out[i++] = '\n';
            else out[i++] = *p;
            p++;
            continue;
        }
        out[i++] = *p++;
    }
    out[i] = '\0';
    return 0;
}

static void parse_track_ids_array(const char *json, AiResult *res)
{
    res->track_count = 0;
    const char *p = strstr(json, "\"track_ids\"");
    if (!p) return;
    p = strchr(p, '[');
    if (!p) return;
    const char *end = strchr(p, ']');
    if (!end) return;
    p++;
    while (p < end && res->track_count < MAX_PLAYLIST_ITEMS) {
        const char *q1 = strchr(p, '\"');
        if (!q1 || q1 >= end) break;
        const char *q2 = strchr(q1 + 1, '\"');
        if (!q2 || q2 >= end) break;
        size_t len = (size_t)(q2 - q1 - 1);
        if (len > 0 && len < 16) {
            memcpy(res->track_ids[res->track_count], q1 + 1, len);
            res->track_ids[res->track_count][len] = '\0';
            /* 提取对应的理由 */
            extract_str_field(json, res->track_ids[res->track_count],
                              res->track_reasons[res->track_count], 160);
            res->track_count++;
        }
        p = q2 + 1;
    }
}

static void *ai_worker_thread(void *arg)
{
    AiWorkerJob *job = (AiWorkerJob *)arg;
    pid_t pid = fork();
    int exec_ok = 0;

    if (pid == 0) {
        int dn = open("/dev/null", O_RDWR);
        if (dn >= 0) { dup2(dn, 0); dup2(dn, 1); dup2(dn, 2); if (dn > 2) close(dn); }
        const char *argv[] = {"python3", job->bridge_path, job->cfg_path, job->req_path, job->out_path, NULL};
        execvp("python3", (char *const *)argv);
        _exit(127);
    } else if (pid > 0) {
        /* 最多等待 20 秒，期间可被新请求提前作废 */
        for (int i = 0; i < 200; i++) {
            int st = 0;
            pid_t w = waitpid(pid, &st, WNOHANG);
            if (w == pid) {
                if (WIFEXITED(st) && WEXITSTATUS(st) == 0) exec_ok = 1;
                break;
            }
            pthread_mutex_lock(&g_ai_mtx);
            int stale = (job->seq != g_active_seq);
            pthread_mutex_unlock(&g_ai_mtx);
            if (stale) {
                kill(pid, SIGTERM);
                waitpid(pid, &st, 0);
                break;
            }
            struct timespec ts = {0, 100000000}; /* 100ms */
            nanosleep(&ts, NULL);
        }
        if (waitpid(pid, NULL, WNOHANG) == 0) {
            kill(pid, SIGKILL);
            waitpid(pid, NULL, 0);
        }
    }

    AiResult parsed;
    memset(&parsed, 0, sizeof(parsed));
    parsed.seq = job->seq;
    snprintf(parsed.task, sizeof(parsed.task), "%s", job->task);
    parsed.updated_at = time(NULL);

    if (exec_ok) {
        FILE *fp = fopen(job->out_path, "rb");
        if (fp) {
            fseek(fp, 0, SEEK_END);
            long sz = ftell(fp);
            fseek(fp, 0, SEEK_SET);
            if (sz > 0 && sz < 131072) {
                char *buf = (char *)malloc((size_t)sz + 1);
                if (buf) {
                    size_t got = fread(buf, 1, (size_t)sz, fp);
                    buf[got] = '\0';
                    char mode[32] = {0};
                    extract_str_field(buf, "mode", mode, sizeof(mode));
                    extract_str_field(buf, "reason", parsed.status_msg, sizeof(parsed.status_msg));
                    extract_str_field(buf, "summary", parsed.summary, sizeof(parsed.summary));
                    extract_str_field(buf, "warning", parsed.warning, sizeof(parsed.warning));
                    extract_str_field(buf, "dj_intro", parsed.dj_intro, sizeof(parsed.dj_intro));
                    parse_track_ids_array(buf, &parsed);
                    parsed.status = (strcmp(mode, "ai_real") == 0) ? AI_DONE_REAL : AI_DONE_LOCAL_FALLBACK;
                    free(buf);
                }
            }
            fclose(fp);
        } else {
            parsed.status = AI_ERROR;
            snprintf(parsed.status_msg, sizeof(parsed.status_msg), "无法读取 AI 响应文件");
        }
    } else {
        parsed.status = AI_ERROR;
        snprintf(parsed.status_msg, sizeof(parsed.status_msg), "AI 请求超时或执行失败，保持本地规则模式");
    }

    remove(job->req_path);
    remove(job->out_path);

    pthread_mutex_lock(&g_ai_mtx);
    if (job->seq == g_active_seq) {
        g_ai_res = parsed;
        g_loading = 0;
    }
    pthread_mutex_unlock(&g_ai_mtx);

    free(job);
    return NULL;
}

int ai_client_init(const char *base_dir)
{
    if (base_dir) snprintf(g_base_dir, sizeof(g_base_dir), "%s", base_dir);
    pthread_mutex_lock(&g_ai_mtx);
    memset(&g_ai_res, 0, sizeof(g_ai_res));
    g_ai_res.status = AI_IDLE;
    g_loading = 0;
    pthread_mutex_unlock(&g_ai_mtx);
    return 0;
}

void ai_client_cleanup(void)
{
    ai_client_invalidate_inflight();
}

void ai_client_invalidate_inflight(void)
{
    pthread_mutex_lock(&g_ai_mtx);
    g_active_seq++;
    g_loading = 0;
    pthread_mutex_unlock(&g_ai_mtx);
}

int ai_client_is_loading(void)
{
    pthread_mutex_lock(&g_ai_mtx);
    int v = g_loading;
    pthread_mutex_unlock(&g_ai_mtx);
    return v;
}

void ai_client_get_result(AiResult *out_res)
{
    if (!out_res) return;
    pthread_mutex_lock(&g_ai_mtx);
    *out_res = g_ai_res;
    pthread_mutex_unlock(&g_ai_mtx);
}

int ai_client_request(const char *task, const MediaLibrary *lib,
                      const UserDataStore *store, int user_idx,
                      const UserStats *stats, const char *user_query,
                      const char *extra_ctx)
{
    if (!task || !lib || !store) return -1;

    pthread_mutex_lock(&g_ai_mtx);
    if (g_loading && strcmp(g_ai_res.task, task) == 0) {
        pthread_mutex_unlock(&g_ai_mtx);
        return 0; /* 防重复点击 */
    }
    int seq = ++g_active_seq;
    g_loading = 1;
    memset(&g_ai_res, 0, sizeof(g_ai_res));
    g_ai_res.seq = seq;
    g_ai_res.status = AI_LOADING;
    snprintf(g_ai_res.task, sizeof(g_ai_res.task), "%s", task);
    snprintf(g_ai_res.status_msg, sizeof(g_ai_res.status_msg), "正在异步请求模型（不阻塞播放与操作）...");
    pthread_mutex_unlock(&g_ai_mtx);

    AiWorkerJob *job = (AiWorkerJob *)calloc(1, sizeof(AiWorkerJob));
    if (!job) return -1;
    job->seq = seq;
    snprintf(job->task, sizeof(job->task), "%s", task);
    snprintf(job->req_path, sizeof(job->req_path), "/tmp/ai_req_%d_%d.json", (int)getpid(), seq);
    snprintf(job->out_path, sizeof(job->out_path), "/tmp/ai_out_%d_%d.json", (int)getpid(), seq);
    snprintf(job->bridge_path, sizeof(job->bridge_path), "%s/scripts/ai_bridge.py", g_base_dir);

    snprintf(job->cfg_path, sizeof(job->cfg_path), "%s/config/ai_config.json", g_base_dir);
    if (access(job->cfg_path, R_OK) != 0) {
        snprintf(job->cfg_path, sizeof(job->cfg_path), "%s/config/ai_config.example.json", g_base_dir);
    }

    FILE *fp = fopen(job->req_path, "w");
    if (!fp) {
        free(job);
        return -1;
    }

    const UserProfile *u = &store->users[user_idx];
    char esc_q[512], esc_ex[512];
    json_escape(user_query ? user_query : "", esc_q, sizeof(esc_q));
    json_escape(extra_ctx ? extra_ctx : "", esc_ex, sizeof(esc_ex));

    fprintf(fp, "{\n  \"task\": \"%s\",\n  \"user\": \"%s\",\n  \"query\": \"%s\",\n  \"extra\": \"%s\",\n",
            task, u->display_name, esc_q, esc_ex);
    fprintf(fp, "  \"stats\": {\"total_real_sec\": %d, \"total_plays\": %d, \"complete_plays\": %d, \"skip_count\": %d, \"fav_count\": %d, \"sparse_data\": %s},\n",
            stats ? stats->total_real_sec : 0,
            stats ? stats->total_real_plays : 0,
            stats ? stats->complete_plays : 0,
            stats ? stats->skip_count : 0,
            u->fav_count,
            (!stats || stats->sparse_data) ? "true" : "false");

    fprintf(fp, "  \"favorites\": [");
    for (int i = 0; i < u->fav_count; i++) fprintf(fp, "%s\"%s\"", i ? "," : "", u->fav_ids[i]);
    fprintf(fp, "],\n  \"dislikes\": [");
    for (int i = 0; i < u->dislike_count; i++) fprintf(fp, "%s\"%s\"", i ? "," : "", u->dislike_ids[i]);
    fprintf(fp, "],\n  \"catalog\": [\n");

    int max_c = lib->track_count < 40 ? lib->track_count : 40;
    for (int i = 0; i < max_c; i++) {
        const Track *t = &lib->tracks[i];
        char et[160], eg[64], em[64], es[128];
        json_escape(t->title, et, sizeof(et));
        json_escape(t->genre, eg, sizeof(eg));
        json_escape(t->mood, em, sizeof(em));
        json_escape(t->scene, es, sizeof(es));
        fprintf(fp, "    {\"id\":\"%s\",\"title\":\"%s\",\"genre\":\"%s\",\"mood\":\"%s\",\"scene\":\"%s\",\"vocal\":%s,\"bpm\":%d,\"duration_sec\":%d}%s\n",
                t->id, et, eg, em, es, t->vocal ? "true" : "false", t->bpm, t->duration_sec,
                (i + 1 < max_c) ? "," : "");
    }
    fprintf(fp, "  ]\n}\n");
    fclose(fp);

    pthread_t tid;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&tid, &attr, ai_worker_thread, job) != 0) {
        pthread_attr_destroy(&attr);
        remove(job->req_path);
        free(job);
        pthread_mutex_lock(&g_ai_mtx);
        g_loading = 0;
        g_ai_res.status = AI_ERROR;
        pthread_mutex_unlock(&g_ai_mtx);
        return -1;
    }
    pthread_attr_destroy(&attr);
    return 0;
}

int ai_client_load_cached_analysis(const char *user_id, char *out_buf, size_t out_sz)
{
    if (!user_id || !out_buf) return -1;
    char path[320];
    snprintf(path, sizeof(path), "%s/data/last_analysis_%s.txt", g_base_dir, user_id);
    FILE *fp = fopen(path, "r");
    if (!fp) return -1;
    size_t got = fread(out_buf, 1, out_sz - 1, fp);
    out_buf[got] = '\0';
    fclose(fp);
    return got > 0 ? 0 : -1;
}

void ai_client_save_cached_analysis(const char *user_id, const char *text)
{
    if (!user_id || !text || !text[0]) return;
    char path[320];
    snprintf(path, sizeof(path), "%s/data/last_analysis_%s.txt", g_base_dir, user_id);
    FILE *fp = fopen(path, "w");
    if (fp) {
        fprintf(fp, "%s", text);
        fclose(fp);
    }
}

int ai_client_load_dj_cache(const char *key, char *out_buf, size_t out_sz)
{
    if (!key || !out_buf) return -1;
    char path[320];
    snprintf(path, sizeof(path), "%s/data/dj_cache.txt", g_base_dir);
    FILE *fp = fopen(path, "r");
    if (!fp) return -1;
    char line[512];
    int found = -1;
    while (fgets(line, sizeof(line), fp)) {
        char *bar = strchr(line, '|');
        if (!bar) continue;
        *bar = '\0';
        if (strcmp(line, key) == 0) {
            char *val = bar + 1;
            size_t len = strlen(val);
            while (len > 0 && (val[len - 1] == '\n' || val[len - 1] == '\r')) val[--len] = '\0';
            snprintf(out_buf, out_sz, "%s", val);
            found = 0;
            break;
        }
    }
    fclose(fp);
    return found;
}

void ai_client_save_dj_cache(const char *key, const char *intro)
{
    if (!key || !intro || !intro[0]) return;
    char existing[512];
    if (ai_client_load_dj_cache(key, existing, sizeof(existing)) == 0) return;
    char path[320];
    snprintf(path, sizeof(path), "%s/data/dj_cache.txt", g_base_dir);
    FILE *fp = fopen(path, "a");
    if (fp) {
        fprintf(fp, "%s|%s\n", key, intro);
        fclose(fp);
    }
}

void ai_client_get_config_summary(char *out_buf, size_t out_sz)
{
    char cfg_path[320];
    int has_real_cfg = 0;
    snprintf(cfg_path, sizeof(cfg_path), "%s/config/ai_config.json", g_base_dir);
    if (access(cfg_path, R_OK) == 0) has_real_cfg = 1;
    else snprintf(cfg_path, sizeof(cfg_path), "%s/config/ai_config.example.json", g_base_dir);

    FILE *fp = fopen(cfg_path, "rb");
    if (!fp) {
        snprintf(out_buf, out_sz, "未找到配置文件（当前使用本地规则降级）");
        return;
    }
    char buf[2048];
    size_t got = fread(buf, 1, sizeof(buf) - 1, fp);
    buf[got] = '\0';
    fclose(fp);

    char provider[64] = "local_only", model[64] = "未设置", file_key[32] = "";
    extract_str_field(buf, "provider", provider, sizeof(provider));
    extract_str_field(buf, "model", model, sizeof(model));
    extract_str_field(buf, "api_key", file_key, sizeof(file_key));
    int enabled = (strstr(buf, "\"enabled\": true") != NULL || strstr(buf, "\"enabled\":true") != NULL);
    const char *ds_key = getenv("DEEPSEEK_API_KEY");
    const char *ai_key = getenv("AI_API_KEY");
    int has_key = ((ds_key && ds_key[0] != '\0') ||
                   (ai_key && ai_key[0] != '\0') ||
                   (file_key[0] != '\0'));

    snprintf(out_buf, out_sz,
             "配置:%s | 启用:%s | 协议:%s | 模型:%s | 密钥:%s",
             has_real_cfg ? "ai_config.json" : "example示例",
             enabled ? "是" : "否(本地规则)",
             provider, model,
             has_key ? "已设置" : "未设置");
}

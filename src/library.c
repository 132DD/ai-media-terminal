#include "library.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static int has_ext(const char *name, const char *ext)
{
    size_t nl = strlen(name), el = strlen(ext);
    if (nl <= el) return 0;
    return strcasecmp(name + nl - el, ext) == 0;
}

static int probe_wav_duration(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    uint8_t riff[12];
    if (fread(riff, 1, 12, fp) != 12 || memcmp(riff, "RIFF", 4) != 0 || memcmp(riff + 8, "WAVE", 4) != 0) {
        fclose(fp);
        return 0;
    }
    uint32_t byte_rate = 0, data_size = 0;
    while (!feof(fp)) {
        uint8_t ch[8];
        if (fread(ch, 1, 8, fp) != 8) break;
        uint32_t sz = (uint32_t)ch[4] | ((uint32_t)ch[5] << 8) |
                      ((uint32_t)ch[6] << 16) | ((uint32_t)ch[7] << 24);
        if (memcmp(ch, "fmt ", 4) == 0 && sz >= 16) {
            uint8_t fmt[16];
            if (fread(fmt, 1, 16, fp) == 16) {
                byte_rate = (uint32_t)fmt[8] | ((uint32_t)fmt[9] << 8) |
                            ((uint32_t)fmt[10] << 16) | ((uint32_t)fmt[11] << 24);
            }
            if (sz > 16) fseek(fp, (long)(sz - 16), SEEK_CUR);
        } else if (memcmp(ch, "data", 4) == 0) {
            data_size = sz;
            break;
        } else {
            fseek(fp, (long)(sz + (sz & 1U)), SEEK_CUR);
        }
    }
    fclose(fp);
    if (byte_rate > 0 && data_size > 0) {
        int d = (int)((data_size + byte_rate / 2) / byte_rate);
        return d > 0 ? d : 1;
    }
    return 0;
}

/* 轻量级 JSON 字段提取（仅用于受控的 catalog.json 对象） */
static int json_get_str(const char *obj, const char *key, char *out, size_t out_sz)
{
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(obj, pat);
    if (!p) return -1;
    p += strlen(pat);
    while (*p && (*p == ' ' || *p == ':' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
    if (*p != '\"') return -1;
    p++;
    size_t i = 0;
    while (*p && *p != '\"' && i + 1 < out_sz) {
        if (*p == '\\' && *(p + 1)) p++;
        out[i++] = *p++;
    }
    out[i] = '\0';
    return 0;
}

static int json_get_int(const char *obj, const char *key, int def_val)
{
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(obj, pat);
    if (!p) return def_val;
    p += strlen(pat);
    while (*p && (*p == ' ' || *p == ':' || *p == '\t')) p++;
    if (strncmp(p, "true", 4) == 0) return 1;
    if (strncmp(p, "false", 5) == 0) return 0;
    if (*p == '-' || isdigit((unsigned char)*p)) return atoi(p);
    return def_val;
}

static int cmp_photo(const void *a, const void *b)
{
    const PhotoItem *pa = (const PhotoItem *)a;
    const PhotoItem *pb = (const PhotoItem *)b;
    return strcmp(pa->file_path, pb->file_path);
}

static int cmp_video(const void *a, const void *b)
{
    const VideoItem *va = (const VideoItem *)a;
    const VideoItem *vb = (const VideoItem *)b;
    return strcmp(va->file_path, vb->file_path);
}

static void infer_photo_meta(const char *fname, PhotoItem *item)
{
    snprintf(item->title, sizeof(item->title), "%.90s", fname);
    snprintf(item->theme, sizeof(item->theme), "%s", "日常");
    if (strstr(fname, "campus")) {
        snprintf(item->title, sizeof(item->title), "校园回忆 · 银杏大道");
        snprintf(item->theme, sizeof(item->theme), "校园回忆");
    } else if (strstr(fname, "coast") || strstr(fname, "trip")) {
        snprintf(item->title, sizeof(item->title), "海滨旅行 · 蓝湾日落");
        snprintf(item->theme, sizeof(item->theme), "旅行");
    } else if (strstr(fname, "night")) {
        snprintf(item->title, sizeof(item->title), "城市夜景 · 霓虹天际");
        snprintf(item->theme, sizeof(item->theme), "夜景");
    } else if (strstr(fname, "coffee") || strstr(fname, "daily")) {
        snprintf(item->title, sizeof(item->title), "日常时光 · 午后书桌");
        snprintf(item->theme, sizeof(item->theme), "日常");
    } else if (strstr(fname, "party")) {
        snprintf(item->title, sizeof(item->title), "活力聚会 · 律动光影");
        snprintf(item->theme, sizeof(item->theme), "聚会");
    } else if (strstr(fname, "mountain") || strstr(fname, "dawn")) {
        snprintf(item->title, sizeof(item->title), "晨曦山岚 · 云海微光");
        snprintf(item->theme, sizeof(item->theme), "旅行");
    }
}

int library_scan(MediaLibrary *lib, const char *base_dir)
{
    if (!lib || !base_dir) return -1;
    memset(lib, 0, sizeof(*lib));

    /* 1. 加载 music/catalog.json */
    char cat_path[300];
    snprintf(cat_path, sizeof(cat_path), "%s/media/music/catalog.json", base_dir);
    FILE *fp = fopen(cat_path, "rb");
    if (fp) {
        fseek(fp, 0, SEEK_END);
        long sz = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        if (sz > 0 && sz < 1024 * 1024) {
            char *buf = (char *)malloc((size_t)sz + 1);
            if (buf) {
                size_t got = fread(buf, 1, (size_t)sz, fp);
                buf[got] = '\0';
                const char *cur = buf;
                while (lib->track_count < MAX_TRACKS) {
                    const char *ob = strchr(cur, '{');
                    if (!ob) break;
                    const char *oe = strchr(ob, '}');
                    if (!oe) break;
                    size_t olen = (size_t)(oe - ob + 1);
                    char *obj = (char *)malloc(olen + 1);
                    if (obj) {
                        memcpy(obj, ob, olen);
                        obj[olen] = '\0';
                        Track t;
                        memset(&t, 0, sizeof(t));
                        char fname[128] = {0}, lrcname[128] = {0};
                        json_get_str(obj, "id", t.id, sizeof(t.id));
                        json_get_str(obj, "title", t.title, sizeof(t.title));
                        json_get_str(obj, "artist", t.artist, sizeof(t.artist));
                        json_get_str(obj, "genre", t.genre, sizeof(t.genre));
                        json_get_str(obj, "mood", t.mood, sizeof(t.mood));
                        json_get_str(obj, "scene", t.scene, sizeof(t.scene));
                        json_get_str(obj, "file", fname, sizeof(fname));
                        json_get_str(obj, "lrc", lrcname, sizeof(lrcname));
                        json_get_str(obj, "source", t.source, sizeof(t.source));
                        t.vocal = json_get_int(obj, "vocal", 0);
                        t.bpm = json_get_int(obj, "bpm", 0);
                        t.duration_sec = json_get_int(obj, "duration_sec", 0);
                        if (t.id[0] && fname[0]) {
                            snprintf(t.file_path, sizeof(t.file_path), "%s/media/music/%s", base_dir, fname);
                            if (lrcname[0]) {
                                snprintf(t.lrc_path, sizeof(t.lrc_path), "%s/media/music/%s", base_dir, lrcname);
                            }
                            if (access(t.file_path, R_OK) == 0) {
                                if (t.duration_sec <= 0 && has_ext(t.file_path, ".wav")) {
                                    t.duration_sec = probe_wav_duration(t.file_path);
                                }
                                lib->tracks[lib->track_count++] = t;
                            }
                        }
                        free(obj);
                    }
                    cur = oe + 1;
                }
                free(buf);
            }
        }
        fclose(fp);
    }

    /* 2. 扫描 media/music 下用户新增的音频文件（不编造未知元数据） */
    char music_dir[300];
    snprintf(music_dir, sizeof(music_dir), "%s/media/music", base_dir);
    DIR *d = opendir(music_dir);
    if (d) {
        struct dirent *de;
        int extra_idx = 1;
        while ((de = readdir(d)) != NULL && lib->track_count < MAX_TRACKS) {
            if (de->d_name[0] == '.') continue;
            if (!has_ext(de->d_name, ".wav") && !has_ext(de->d_name, ".mp3") &&
                !has_ext(de->d_name, ".flac") && !has_ext(de->d_name, ".ogg")) {
                continue;
            }
            char full[300];
            snprintf(full, sizeof(full), "%s/%s", music_dir, de->d_name);
            int exists = 0;
            for (int i = 0; i < lib->track_count; i++) {
                if (strcmp(lib->tracks[i].file_path, full) == 0) {
                    exists = 1;
                    break;
                }
            }
            if (exists) continue;

            Track t;
            memset(&t, 0, sizeof(t));
            snprintf(t.id, sizeof(t.id), "U%02d", extra_idx++);
            snprintf(t.title, sizeof(t.title), "%.90s", de->d_name);
            snprintf(t.artist, sizeof(t.artist), "未知歌手");
            snprintf(t.genre, sizeof(t.genre), "未分类");
            snprintf(t.mood, sizeof(t.mood), "未知");
            snprintf(t.scene, sizeof(t.scene), "日常");
            snprintf(t.source, sizeof(t.source), "user_local");
            snprintf(t.file_path, sizeof(t.file_path), "%s", full);
            if (has_ext(full, ".wav")) t.duration_sec = probe_wav_duration(full);
            lib->tracks[lib->track_count++] = t;
        }
        closedir(d);
    }

    /* 3. 扫描视频目录 */
    char video_dir[300];
    snprintf(video_dir, sizeof(video_dir), "%s/media/video", base_dir);
    d = opendir(video_dir);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && lib->video_count < MAX_VIDEOS) {
            if (de->d_name[0] == '.') continue;
            if (!has_ext(de->d_name, ".avi") && !has_ext(de->d_name, ".mp4") && !has_ext(de->d_name, ".mkv")) {
                continue;
            }
            VideoItem v;
            memset(&v, 0, sizeof(v));
            snprintf(v.file_path, sizeof(v.file_path), "%.200s/%.50s", video_dir, de->d_name);
            if (strstr(de->d_name, "campus")) snprintf(v.title, sizeof(v.title), "01 校园风光短片");
            else if (strstr(de->d_name, "ocean")) snprintf(v.title, sizeof(v.title), "02 海滨帆影漫游");
            else if (strstr(de->d_name, "night")) snprintf(v.title, sizeof(v.title), "03 城市霓虹律动");
            else snprintf(v.title, sizeof(v.title), "%.90s", de->d_name);
            v.duration_sec = 12;
            lib->videos[lib->video_count++] = v;
        }
        closedir(d);
        if (lib->video_count > 1) {
            qsort(lib->videos, (size_t)lib->video_count, sizeof(VideoItem), cmp_video);
        }
    }

    /* 4. 扫描相册目录 */
    char photo_dir[300];
    snprintf(photo_dir, sizeof(photo_dir), "%s/assets/photos", base_dir);
    d = opendir(photo_dir);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && lib->photo_count < MAX_PHOTOS) {
            if (de->d_name[0] == '.') continue;
            if (!has_ext(de->d_name, ".bmp")) continue;
            PhotoItem p;
            memset(&p, 0, sizeof(p));
            snprintf(p.file_path, sizeof(p.file_path), "%.200s/%.50s", photo_dir, de->d_name);
            infer_photo_meta(de->d_name, &p);
            lib->photos[lib->photo_count++] = p;
        }
        closedir(d);
        if (lib->photo_count > 1) {
            qsort(lib->photos, (size_t)lib->photo_count, sizeof(PhotoItem), cmp_photo);
        }
    }
    return 0;
}

int library_find_track_by_id(const MediaLibrary *lib, const char *id)
{
    if (!lib || !id || !id[0]) return -1;
    for (int i = 0; i < lib->track_count; i++) {
        if (strcmp(lib->tracks[i].id, id) == 0) return i;
    }
    return -1;
}

int library_filter_tracks(const MediaLibrary *lib, const char *query_utf8,
                          const char *genre_filter, int *out_indices, int max_out)
{
    if (!lib || !out_indices || max_out <= 0) return 0;
    int cnt = 0;
    int has_q = (query_utf8 && query_utf8[0]);
    int has_g = (genre_filter && genre_filter[0] && strcmp(genre_filter, "全部") != 0);

    for (int i = 0; i < lib->track_count && cnt < max_out; i++) {
        const Track *t = &lib->tracks[i];
        if (has_g && strcmp(t->genre, genre_filter) != 0) continue;
        if (has_q) {
            if (!strstr(t->title, query_utf8) &&
                !strstr(t->artist, query_utf8) &&
                !strstr(t->genre, query_utf8) &&
                !strstr(t->mood, query_utf8) &&
                !strstr(t->scene, query_utf8) &&
                !strstr(t->id, query_utf8)) {
                continue;
            }
        }
        out_indices[cnt++] = i;
    }
    return cnt;
}

int library_load_lrc(const char *lrc_path, LyricLine *lines, int max_lines)
{
    if (!lrc_path || !lrc_path[0] || !lines || max_lines <= 0) return 0;
    FILE *fp = fopen(lrc_path, "r");
    if (!fp) return 0;
    char buf[256];
    int count = 0;
    while (fgets(buf, sizeof(buf), fp) && count < max_lines) {
        int mm = 0, ss = 0, cs = 0;
        char *rb = strchr(buf, ']');
        if (buf[0] == '[' && rb && sscanf(buf + 1, "%d:%d.%d", &mm, &ss, &cs) >= 2) {
            rb++;
            size_t len = strlen(rb);
            while (len > 0 && (rb[len - 1] == '\n' || rb[len - 1] == '\r')) {
                rb[--len] = '\0';
            }
            if (len > 0) {
                lines[count].time_ms = (mm * 60 + ss) * 1000 + cs * 10;
                snprintf(lines[count].text, sizeof(lines[count].text), "%s", rb);
                count++;
            }
        }
    }
    fclose(fp);
    return count;
}

const char *library_active_lyric(const LyricLine *lines, int line_count, int pos_ms, int *out_active_idx)
{
    if (out_active_idx) *out_active_idx = -1;
    if (!lines || line_count <= 0) return "";
    int best = 0;
    for (int i = 0; i < line_count; i++) {
        if (lines[i].time_ms <= pos_ms) best = i;
        else break;
    }
    if (out_active_idx) *out_active_idx = best;
    return lines[best].text;
}

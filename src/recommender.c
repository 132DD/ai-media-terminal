#include "recommender.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int idx;
    float score;
    char reason[160];
} ScoredTrack;

static int cmp_scored_desc(const void *a, const void *b)
{
    const ScoredTrack *sa = (const ScoredTrack *)a;
    const ScoredTrack *sb = (const ScoredTrack *)b;
    if (sb->score > sa->score) return 1;
    if (sb->score < sa->score) return -1;
    return sa->idx - sb->idx;
}

static int track_has_genre(const UserProfile *u, const char *genre)
{
    for (int i = 0; i < u->pref_genre_count; i++) {
        if (strcmp(u->pref_genres[i], genre) == 0) return 1;
    }
    return 0;
}

void rec_compute_stats(const MediaLibrary *lib, const UserDataStore *store,
                       int user_idx, UserStats *out_stats)
{
    memset(out_stats, 0, sizeof(*out_stats));
    if (!lib || !store || user_idx < 0 || user_idx >= 2) return;

    const UserProfile *u = &store->users[user_idx];
    time_t now = time(NULL);
    time_t day_cutoff = now - 86400;
    time_t week_cutoff = now - 7 * 86400;

    int track_sec[MAX_TRACKS] = {0};
    int track_plays[MAX_TRACKS] = {0};
    char g_names[16][32];
    int g_sec[16] = {0};
    int g_cnt = 0;

    /* 始终直接读取该用户专属历史日志，确保用户间完全隔离 */
    char path[320];
    snprintf(path, sizeof(path), "%s/history_%s.log", store->data_dir, u->id);
    FILE *fp = fopen(path, "r");
    if (fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            ListenEvent ev;
            memset(&ev, 0, sizeof(ev));
            long ts = 0;
            int reason = 0;
            if (sscanf(line, "%ld\t%23s\t%15s\t%d\t%d\t%d\t%d\t%d",
                       &ts, ev.user_id, ev.track_id, &ev.listened_sec,
                       &ev.track_duration, &ev.seeked_to_end, &reason,
                       &ev.is_test_mode) != 8) {
                continue;
            }
            if (ev.is_test_mode) continue; /* 测试操作不计入个人偏好 */
            if (strcmp(ev.user_id, u->id) != 0) continue;

            ev.timestamp = (time_t)ts;
            ev.end_reason = (EndReason)reason;

            out_stats->total_real_sec += ev.listened_sec;
            out_stats->total_real_plays++;
            if (ev.end_reason == END_NATURAL && !ev.seeked_to_end &&
                (ev.track_duration <= 0 || ev.listened_sec * 10 >= ev.track_duration * 6)) {
                out_stats->complete_plays++;
            }
            if (ev.end_reason == END_SKIP_MANUAL && ev.listened_sec < 8) {
                out_stats->skip_count++;
            }
            if (ev.timestamp >= day_cutoff) {
                out_stats->today_sec += ev.listened_sec;
                out_stats->today_plays++;
            }
            if (ev.timestamp >= week_cutoff) {
                out_stats->week_sec += ev.listened_sec;
                out_stats->week_plays++;
            }

            int tidx = library_find_track_by_id(lib, ev.track_id);
            if (tidx >= 0) {
                track_sec[tidx] += ev.listened_sec;
                track_plays[tidx]++;
                const char *gn = lib->tracks[tidx].genre;
                int gi = -1;
                for (int k = 0; k < g_cnt; k++) {
                    if (strcmp(g_names[k], gn) == 0) { gi = k; break; }
                }
                if (gi < 0 && g_cnt < 16) {
                    gi = g_cnt++;
                    snprintf(g_names[gi], 32, "%s", gn);
                }
                if (gi >= 0) g_sec[gi] += ev.listened_sec;
            }
        }
        fclose(fp);
    }

    /* 若尚无真实播放记录但有收藏/偏好引导，则标记数据稀疏并可统计收藏分布 */
    out_stats->sparse_data = (out_stats->total_real_plays < 3 || out_stats->total_real_sec < 30);

    /* 排序常听歌曲 Top 5 */
    for (int k = 0; k < 5; k++) {
        int best_i = -1, best_s = 0;
        for (int i = 0; i < lib->track_count; i++) {
            if (track_sec[i] > best_s) {
                int used = 0;
                for (int j = 0; j < k; j++) {
                    if (out_stats->top_track_idx[j] == i) { used = 1; break; }
                }
                if (!used) { best_s = track_sec[i]; best_i = i; }
            }
        }
        if (best_i >= 0) {
            out_stats->top_track_idx[out_stats->top_track_count] = best_i;
            out_stats->top_track_sec[out_stats->top_track_count] = track_sec[best_i];
            out_stats->top_track_plays[out_stats->top_track_count] = track_plays[best_i];
            out_stats->top_track_count++;
        }
    }

    /* 排序类型分布 Top 6 */
    int total_g_sec = 0;
    for (int i = 0; i < g_cnt; i++) total_g_sec += g_sec[i];
    for (int k = 0; k < 6 && k < g_cnt; k++) {
        int best = -1, bs = -1;
        for (int i = 0; i < g_cnt; i++) {
            int used = 0;
            for (int j = 0; j < k; j++) {
                if (strcmp(out_stats->top_genres[j], g_names[i]) == 0) { used = 1; break; }
            }
            if (!used && g_sec[i] > bs) { bs = g_sec[i]; best = i; }
        }
        if (best >= 0 && bs > 0) {
            snprintf(out_stats->top_genres[out_stats->genre_count], 32, "%s", g_names[best]);
            out_stats->top_genre_sec[out_stats->genre_count] = bs;
            out_stats->top_genre_pct[out_stats->genre_count] = total_g_sec > 0 ? (bs * 100 / total_g_sec) : 0;
            out_stats->genre_count++;
        }
    }
}

void rec_build_local_taste_summary(const MediaLibrary *lib, const UserProfile *u,
                                   const UserStats *st, char *out_buf, size_t out_sz)
{
    if (!lib || !u || !st || !out_buf) return;
    if (st->total_real_plays == 0 && u->fav_count == 0 && u->pref_genre_count == 0) {
        snprintf(out_buf, out_sz,
                 "【初步分析（数据不足）】%s 暂无真实听歌记录与收藏。请先听几首歌或在上方选择偏好风格，系统将基于行为与曲目标签形成个人口味画像。",
                 u->display_name);
        return;
    }

    char top_g[64] = "暂无";
    if (st->genre_count > 0) {
        snprintf(top_g, sizeof(top_g), "%s(%d%%)", st->top_genres[0], st->top_genre_pct[0]);
    } else if (u->pref_genre_count > 0) {
        snprintf(top_g, sizeof(top_g), "%s(初始选择)", u->pref_genres[0]);
    }

    char top_t[96] = "暂无常听记录";
    if (st->top_track_count > 0) {
        int idx = st->top_track_idx[0];
        snprintf(top_t, sizeof(top_t), "《%s》(%ds/%d次)",
                 lib->tracks[idx].title, st->top_track_sec[0], st->top_track_plays[0]);
    }

    snprintf(out_buf, out_sz,
             "%s基于行为与曲目标签的本地统计：%s 累计真实收听 %d 秒（共 %d 次，完播 %d 次，跳过 %d 次），收藏 %d 首。主偏好风格为 %s，最常听曲目为 %s。%s",
             st->sparse_data ? "【初步分析（数据较少）】" : "【本地规则统计】",
             u->display_name, st->total_real_sec, st->total_real_plays,
             st->complete_plays, st->skip_count, u->fav_count, top_g, top_t,
             u->is_demo ? "（含初始引导标签）" : "");
}

void rec_finalize_playlist(const MediaLibrary *lib, const char **ids, const char **reasons,
                           int id_count, const char *title, const char *summary,
                           const char *warning, const char *dj_intro,
                           int is_ai_real, int cache_hit, GeneratedPlaylist *out_pl)
{
    memset(out_pl, 0, sizeof(*out_pl));
    snprintf(out_pl->title, sizeof(out_pl->title), "%s", title ? title : "推荐歌单");
    snprintf(out_pl->summary, sizeof(out_pl->summary), "%s", summary ? summary : "");
    snprintf(out_pl->warning, sizeof(out_pl->warning), "%s", warning ? warning : "");
    snprintf(out_pl->dj_intro, sizeof(out_pl->dj_intro), "%s", dj_intro ? dj_intro : "");
    out_pl->is_ai_real = is_ai_real;
    out_pl->cache_hit = cache_hit;
    snprintf(out_pl->source_label, sizeof(out_pl->source_label), "%s",
             is_ai_real ? (cache_hit ? "AI实时+缓存" : "AI实时生成") : "本地规则生成");

    for (int i = 0; i < id_count && out_pl->count < MAX_PLAYLIST_ITEMS; i++) {
        int idx = library_find_track_by_id(lib, ids[i]);
        if (idx < 0) continue; /* 严格剔除不存在的 ID */
        int dup = 0;
        for (int k = 0; k < out_pl->count; k++) {
            if (strcmp(out_pl->track_ids[k], lib->tracks[idx].id) == 0) { dup = 1; break; }
        }
        if (dup) continue;

        int pos = out_pl->count++;
        snprintf(out_pl->track_ids[pos], 16, "%s", lib->tracks[idx].id);
        snprintf(out_pl->reasons[pos], 160, "%s",
                 (reasons && reasons[i] && reasons[i][0]) ? reasons[i] : "符合当前条件与标签");
        out_pl->total_duration_sec += lib->tracks[idx].duration_sec;
    }
}

void rec_nl_playlist_local(const MediaLibrary *lib, const UserDataStore *store,
                           int user_idx, const char *query,
                           const GeneratedPlaylist *prev_pl,
                           GeneratedPlaylist *out_pl)
{
    if (!lib || !store || !out_pl) return;
    const UserProfile *u = &store->users[user_idx];
    const char *q = query ? query : "";

    int want_no_vocal = (strstr(q, "少人声") != NULL || strstr(q, "纯音乐") != NULL || strstr(q, "器乐") != NULL);
    int want_study = (strstr(q, "作业") != NULL || strstr(q, "学习") != NULL || strstr(q, "专注") != NULL || strstr(q, "自习") != NULL);
    int want_upbeat = (strstr(q, "轻快") != NULL || strstr(q, "欢快") != NULL || strstr(q, "活力") != NULL || strstr(q, "运动") != NULL);
    int want_night = (strstr(q, "夜") != NULL || strstr(q, "睡前") != NULL || strstr(q, "放松") != NULL || strstr(q, "治愈") != NULL);
    int avoid_recent = (strstr(q, "不要刚听") != NULL || strstr(q, "没听过") != NULL || strstr(q, "换") != NULL);
    int target_sec = 120; /* 默认约2分钟示例 */
    if (strstr(q, "半小时") != NULL || strstr(q, "30分") != NULL) target_sec = 1800;
    else if (strstr(q, "10分") != NULL || strstr(q, "十分") != NULL) target_sec = 600;
    else if (strstr(q, "1分") != NULL || strstr(q, "一分") != NULL) target_sec = 60;

    /* 解析“保留第N首” */
    int keep_idx = -1;
    if (prev_pl && prev_pl->count > 0 && strstr(q, "保留") != NULL) {
        if (strstr(q, "第1") || strstr(q, "第一")) keep_idx = 0;
        else if (strstr(q, "第2") || strstr(q, "第二")) keep_idx = 1;
        else if (strstr(q, "第3") || strstr(q, "第三")) keep_idx = 2;
        if (keep_idx >= prev_pl->count) keep_idx = -1;
    }

    ScoredTrack scored[MAX_TRACKS];
    int scnt = 0;

    for (int i = 0; i < lib->track_count; i++) {
        const Track *t = &lib->tracks[i];
        if (userdata_is_dislike(u, t->id)) continue;

        int was_in_prev = 0;
        if (prev_pl) {
            for (int p = 0; p < prev_pl->count; p++) {
                if (strcmp(prev_pl->track_ids[p], t->id) == 0) { was_in_prev = 1; break; }
            }
        }
        int is_kept = (keep_idx >= 0 && strcmp(prev_pl->track_ids[keep_idx], t->id) == 0);
        if (avoid_recent && !is_kept) {
            if (userdata_recently_played(store, u->id, t->id, 60) || was_in_prev) continue;
        }

        float s = 1.0f;
        char reason[160] = {0};

        if (want_no_vocal) {
            if (t->vocal == 0) { s += 4.0f; strncat(reason, "纯器乐无/少人声 ", sizeof(reason) - strlen(reason) - 1); }
            else s -= 3.5f;
        }
        if (want_study) {
            if (strstr(t->scene, "学习") || strstr(t->scene, "作业") || strcmp(t->mood, "专注") == 0 || strcmp(t->mood, "宁静") == 0) {
                s += 3.5f;
                strncat(reason, "适合学习专注 ", sizeof(reason) - strlen(reason) - 1);
            }
        }
        if (want_upbeat) {
            if (t->bpm >= 105 || strcmp(t->mood, "轻快") == 0 || strcmp(t->mood, "欢快") == 0 || strcmp(t->mood, "活力") == 0) {
                s += 3.5f;
                strncat(reason, "节奏轻快有活力 ", sizeof(reason) - strlen(reason) - 1);
            }
        }
        if (want_night) {
            if (strstr(t->scene, "夜") || strstr(t->scene, "睡前") || strcmp(t->mood, "治愈") == 0 || strcmp(t->mood, "放松") == 0) {
                s += 3.2f;
                strncat(reason, "夜间舒缓氛围 ", sizeof(reason) - strlen(reason) - 1);
            }
        }
        if (userdata_is_fav(u, t->id)) { s += 1.5f; strncat(reason, "你曾收藏 ", sizeof(reason) - strlen(reason) - 1); }
        if (track_has_genre(u, t->genre)) s += 1.0f;
        if (is_kept) s += 50.0f;

        if (!reason[0]) snprintf(reason, sizeof(reason), "%s·%s (%d BPM)", t->genre, t->mood, t->bpm);

        scored[scnt].idx = i;
        scored[scnt].score = s;
        snprintf(scored[scnt].reason, sizeof(scored[scnt].reason), "%s", reason);
        scnt++;
    }

    qsort(scored, (size_t)scnt, sizeof(ScoredTrack), cmp_scored_desc);

    const char *ids[MAX_PLAYLIST_ITEMS];
    const char *reasons[MAX_PLAYLIST_ITEMS];
    int pick_cnt = 0;
    int acc_sec = 0;
    int no_vocal_picked = 0;

    for (int i = 0; i < scnt && pick_cnt < 8; i++) {
        const Track *t = &lib->tracks[scored[i].idx];
        ids[pick_cnt] = t->id;
        reasons[pick_cnt] = scored[i].reason;
        acc_sec += t->duration_sec;
        if (t->vocal == 0) no_vocal_picked++;
        pick_cnt++;
        if (acc_sec >= target_sec && pick_cnt >= 4) break;
    }

    char warn[256] = {0};
    if (pick_cnt == 0) {
        snprintf(warn, sizeof(warn), "当前过滤条件后没有可用曲目，请放宽要求或重扫曲库。");
    } else if (want_no_vocal && no_vocal_picked == 0) {
        snprintf(warn, sizeof(warn),
                 "当前曲库均为含人声华语歌曲，暂无纯器乐曲目，已优先挑选舒缓曲目（共%d首/%d分%d秒）；可放入纯音乐扩展。",
                 pick_cnt, acc_sec / 60, acc_sec % 60);
    } else if (target_sec >= 600 && acc_sec < target_sec) {
        snprintf(warn, sizeof(warn),
                 "当前本地曲库满足条件共 %d 首（总时长 %d 分 %d 秒），不足目标 %d 分钟，不编造额外曲目；可开启循环播放。",
                 pick_cnt, acc_sec / 60, acc_sec % 60, target_sec / 60);
    }

    char sum[512];
    snprintf(sum, sizeof(sum), "本地规则已按“%s”从曲库筛选 %d 首真实曲目（合计 %d 秒）。",
             q[0] ? q : "默认偏好", pick_cnt, acc_sec);

    char dj[256];
    snprintf(dj, sizeof(dj), "本次歌单精选 %d 首%s曲目，按贴合度排序，点击即可连续播放。",
             pick_cnt, want_no_vocal ? "少人声/器乐" : "匹配");

    rec_finalize_playlist(lib, ids, reasons, pick_cnt,
                          "自然语言定制歌单", sum, warn, dj, 0, 0, out_pl);
}

void rec_radio_build_queue(const MediaLibrary *lib, const UserDataStore *store,
                           int user_idx, RadioState *radio)
{
    if (!lib || !store || !radio) return;
    const UserProfile *u = &store->users[user_idx];
    UserStats st;
    rec_compute_stats(lib, store, user_idx, &st);

    ScoredTrack scored[MAX_TRACKS];
    int scnt = 0;

    for (int i = 0; i < lib->track_count; i++) {
        const Track *t = &lib->tracks[i];
        if (userdata_is_dislike(u, t->id)) continue;

        float s = 1.0f;
        char reason[160] = {0};
        int is_fav = userdata_is_fav(u, t->id);
        int pref_g = track_has_genre(u, t->genre);
        int recent = userdata_recently_played(store, u->id, t->id, 15);

        if (radio->mode == RADIO_FAMILIAR) {
            if (is_fav) { s += 5.0f; snprintf(reason, sizeof(reason), "熟悉模式：你的收藏曲目"); }
            else if (pref_g) { s += 3.0f; snprintf(reason, sizeof(reason), "熟悉模式：符合偏好风格 %s", t->genre); }
            else snprintf(reason, sizeof(reason), "熟悉模式：曲库补充 %s", t->genre);
        } else if (radio->mode == RADIO_EXPLORE) {
            if (!is_fav && !recent) {
                s += 3.5f;
                snprintf(reason, sizeof(reason), "探索模式：尝试较少收听的 %s 风格", t->genre);
            } else {
                s -= 1.0f;
                snprintf(reason, sizeof(reason), "探索模式：备选 %s 曲目", t->genre);
            }
        } else { /* RADIO_SCENE */
            if (radio->scene_tag[0] && strstr(t->scene, radio->scene_tag)) {
                s += 4.5f;
                snprintf(reason, sizeof(reason), "场景匹配：%s（%s）", t->scene, t->mood);
            } else {
                snprintf(reason, sizeof(reason), "场景电台备选：%s", t->genre);
            }
        }

        /* 叠加实时反馈权重（喜欢 / 减少这类 / 换风格） */
        for (int b = 0; b < radio->genre_bias_count; b++) {
            if (strcmp(radio->genre_names[b], t->genre) == 0) {
                s += radio->genre_bias[b];
                if (radio->genre_bias[b] > 0.5f) {
                    strncat(reason, " + 本次偏好强化", sizeof(reason) - strlen(reason) - 1);
                } else if (radio->genre_bias[b] < -0.5f) {
                    strncat(reason, " (已降权)", sizeof(reason) - strlen(reason) - 1);
                }
            }
        }
        if (recent) s -= 1.2f;

        scored[scnt].idx = i;
        scored[scnt].score = s;
        snprintf(scored[scnt].reason, sizeof(scored[scnt].reason), "%s", reason);
        scnt++;
    }

    qsort(scored, (size_t)scnt, sizeof(ScoredTrack), cmp_scored_desc);

    radio->queue_count = scnt;
    radio->queue_pos = 0;
    for (int i = 0; i < scnt; i++) {
        radio->queue_indices[i] = scored[i].idx;
        snprintf(radio->queue_reasons[i], 160, "%s", scored[i].reason);
    }
    if (scnt > 0) {
        snprintf(radio->current_reason, sizeof(radio->current_reason), "%s", radio->queue_reasons[0]);
    } else {
        snprintf(radio->current_reason, sizeof(radio->current_reason), "当前无符合条件曲目");
    }
}

static void add_genre_bias(RadioState *radio, const char *genre, float delta)
{
    for (int i = 0; i < radio->genre_bias_count; i++) {
        if (strcmp(radio->genre_names[i], genre) == 0) {
            radio->genre_bias[i] += delta;
            return;
        }
    }
    if (radio->genre_bias_count < 16) {
        int pos = radio->genre_bias_count++;
        snprintf(radio->genre_names[pos], 32, "%s", genre);
        radio->genre_bias[pos] = delta;
    }
}

void rec_radio_apply_feedback(const MediaLibrary *lib, UserDataStore *store,
                              int user_idx, RadioState *radio,
                              int current_track_idx, const char *feedback_type)
{
    if (!lib || !store || !radio || current_track_idx < 0 || current_track_idx >= lib->track_count) return;
    const Track *cur = &lib->tracks[current_track_idx];

    if (strcmp(feedback_type, "like") == 0) {
        if (!userdata_is_fav(&store->users[user_idx], cur->id)) {
            userdata_toggle_fav(store, user_idx, cur->id);
        }
        add_genre_bias(radio, cur->genre, 2.5f);
        radio->feedback_seq++;
        rec_radio_build_queue(lib, store, user_idx, radio);
        snprintf(radio->current_reason, sizeof(radio->current_reason),
                 "已反馈【喜欢】《%s》，后续将优先推荐 %s / %s 风格。",
                 cur->title, cur->genre, cur->mood);
    } else if (strcmp(feedback_type, "less") == 0) {
        userdata_set_dislike(store, user_idx, cur->id, 1);
        add_genre_bias(radio, cur->genre, -4.5f);
        radio->feedback_seq++;
        rec_radio_build_queue(lib, store, user_idx, radio);
        snprintf(radio->current_reason, sizeof(radio->current_reason),
                 "已反馈【减少这类】《%s》，已降低 %s 权重并重建后续队列。",
                 cur->title, cur->genre);
    } else if (strcmp(feedback_type, "switch_style") == 0) {
        add_genre_bias(radio, cur->genre, -6.0f);
        radio->feedback_seq++;
        rec_radio_build_queue(lib, store, user_idx, radio);
        snprintf(radio->current_reason, sizeof(radio->current_reason),
                 "已反馈【换一种风格】，跳过 %s 并切换至不同风格候选。", cur->genre);
    }
}

void rec_dual_playlist_local(const MediaLibrary *lib, const UserDataStore *store,
                             DualBias bias, GeneratedPlaylist *out_pl,
                             char *out_shared_summary, size_t shared_sz)
{
    if (!lib || !store || !out_pl) return;
    const UserProfile *ua = &store->users[0];
    const UserProfile *ub = &store->users[1];
    float wa = (bias == DUAL_BIAS_A) ? 0.72f : (bias == DUAL_BIAS_B ? 0.28f : 0.50f);
    float wb = 1.0f - wa;

    char shared_genres[64] = {0};
    int shared_fav_cnt = 0;

    for (int i = 0; i < ua->pref_genre_count; i++) {
        if (track_has_genre(ub, ua->pref_genres[i])) {
            if (shared_genres[0]) strncat(shared_genres, "、", sizeof(shared_genres) - strlen(shared_genres) - 1);
            strncat(shared_genres, ua->pref_genres[i], sizeof(shared_genres) - strlen(shared_genres) - 1);
        }
    }

    ScoredTrack scored[MAX_TRACKS];
    int scnt = 0;
    for (int i = 0; i < lib->track_count; i++) {
        const Track *t = &lib->tracks[i];
        int da = userdata_is_dislike(ua, t->id);
        int db = userdata_is_dislike(ub, t->id);
        if (da && db) continue;

        float sa = 0.0f, sb = 0.0f;
        int fa = userdata_is_fav(ua, t->id);
        int fb = userdata_is_fav(ub, t->id);
        if (fa && fb) shared_fav_cnt++;
        if (fa) sa += 4.0f;
        if (fb) sb += 4.0f;
        if (track_has_genre(ua, t->genre)) sa += 2.2f;
        if (track_has_genre(ub, t->genre)) sb += 2.2f;
        if (da) sa -= 3.5f;
        if (db) sb -= 3.5f;

        float total = wa * sa + wb * sb + 0.5f;
        char reason[160];
        if (fa && fb) snprintf(reason, sizeof(reason), "双方共同收藏 (%s)", t->genre);
        else if (fa) snprintf(reason, sizeof(reason), "照顾用户A收藏 (%s)", t->genre);
        else if (fb) snprintf(reason, sizeof(reason), "照顾用户B收藏 (%s)", t->genre);
        else if (track_has_genre(ua, t->genre) && track_has_genre(ub, t->genre)) {
            snprintf(reason, sizeof(reason), "共同接受风格：%s", t->genre);
        } else {
            snprintf(reason, sizeof(reason), "调和选曲：%s·%s", t->genre, t->mood);
        }

        scored[scnt].idx = i;
        scored[scnt].score = total;
        snprintf(scored[scnt].reason, sizeof(scored[scnt].reason), "%s", reason);
        scnt++;
    }

    qsort(scored, (size_t)scnt, sizeof(ScoredTrack), cmp_scored_desc);
    const char *ids[8];
    const char *reasons[8];
    int cnt = scnt < 8 ? scnt : 8;
    for (int i = 0; i < cnt; i++) {
        ids[i] = lib->tracks[scored[i].idx].id;
        reasons[i] = scored[i].reason;
    }

    const char *bias_str = (bias == DUAL_BIAS_A) ? "更照顾用户A (72:28)" :
                           (bias == DUAL_BIAS_B ? "更照顾用户B (28:72)" : "双方平衡 (50:50)");
    if (out_shared_summary && shared_sz > 0) {
        snprintf(out_shared_summary, shared_sz,
                 "权重模式：%s | 共同收藏：%d 首 | 共同偏好风格：%s",
                 bias_str, shared_fav_cnt, shared_genres[0] ? shared_genres : "互补探索中");
    }

    char dj[256];
    snprintf(dj, sizeof(dj), "双人共同歌单（%s），融合两人的收藏与接受风格，共 %d 首。", bias_str, cnt);
    rec_finalize_playlist(lib, ids, reasons, cnt, "双人共同歌单",
                          out_shared_summary ? out_shared_summary : "", "", dj, 0, 0, out_pl);
}

void rec_photo_music_local(const MediaLibrary *lib, const UserDataStore *store,
                           int user_idx, const char *photo_theme,
                           const char *nl_tweak, GeneratedPlaylist *out_pl)
{
    if (!lib || !store || !out_pl) return;
    const UserProfile *u = &store->users[user_idx];
    const char *theme = (photo_theme && photo_theme[0]) ? photo_theme : "日常";
    const char *tw = nl_tweak ? nl_tweak : "";

    ScoredTrack scored[MAX_TRACKS];
    int scnt = 0;
    for (int i = 0; i < lib->track_count; i++) {
        const Track *t = &lib->tracks[i];
        if (userdata_is_dislike(u, t->id)) continue;
        float s = 1.0f;
        char reason[160] = {0};

        if (strstr(t->scene, theme)) {
            s += 4.5f;
            snprintf(reason, sizeof(reason), "主题“%s”直配：%s·%s", theme, t->genre, t->mood);
        } else if (strcmp(theme, "校园回忆") == 0 && (strcmp(t->genre, "民谣") == 0 || strcmp(t->genre, "纯音乐") == 0)) {
            s += 2.5f;
            snprintf(reason, sizeof(reason), "校园怀旧氛围适配");
        } else if (strcmp(theme, "夜景") == 0 && (strcmp(t->genre, "爵士") == 0 || strcmp(t->genre, "氛围") == 0)) {
            s += 2.5f;
            snprintf(reason, sizeof(reason), "夜景光影氛围适配");
        } else if (strcmp(theme, "聚会") == 0 && t->bpm >= 115) {
            s += 2.5f;
            snprintf(reason, sizeof(reason), "聚会高节拍律动适配");
        } else {
            snprintf(reason, sizeof(reason), "个人偏好衔接：%s", t->genre);
        }

        if (strstr(tw, "轻快") && t->bpm >= 105) s += 2.5f;
        if (strstr(tw, "舒缓") && t->bpm <= 85) s += 2.5f;
        if (strstr(tw, "纯音乐") && t->vocal == 0) s += 3.0f;
        if (userdata_is_fav(u, t->id)) s += 1.2f;
        if (track_has_genre(u, t->genre)) s += 1.0f;

        scored[scnt].idx = i;
        scored[scnt].score = s;
        snprintf(scored[scnt].reason, sizeof(scored[scnt].reason), "%s", reason);
        scnt++;
    }

    qsort(scored, (size_t)scnt, sizeof(ScoredTrack), cmp_scored_desc);
    const char *ids[6];
    const char *reasons[6];
    int cnt = scnt < 6 ? scnt : 6;
    for (int i = 0; i < cnt; i++) {
        ids[i] = lib->tracks[scored[i].idx].id;
        reasons[i] = scored[i].reason;
    }

    char sum[512];
    snprintf(sum, sizeof(sum),
             "【基于用户所选主题“%s”与偏好配乐】%s%s",
             theme, tw[0] ? "已叠加微调要求：" : "未识别图像像素，严格按所选主题与个人偏好匹配。",
             tw[0] ? tw : "");
    rec_finalize_playlist(lib, ids, reasons, cnt, "音乐相册联动歌单", sum, "",
                          "已为所选相册主题匹配背景音乐，开始同步播放与轮播。", 0, 0, out_pl);
}

void rec_build_report_summary(const MediaLibrary *lib, const UserProfile *u,
                              const UserStats *st, int weekly,
                              char *out_buf, size_t out_sz)
{
    int sec = weekly ? st->week_sec : st->today_sec;
    int plays = weekly ? st->week_plays : st->today_plays;
    const char *span = weekly ? "近7日" : "今日";
    if (plays == 0) {
        snprintf(out_buf, out_sz,
                 "%s（%s）暂无有效听歌记录。当前收藏 %d 首。播放音乐（暂停不计入时长）后将自动生成真实统计总结。",
                 u->display_name, span, u->fav_count);
        return;
    }
    const char *top_title = st->top_track_count > 0 ? lib->tracks[st->top_track_idx[0]].title : "暂无";
    const char *top_g = st->genre_count > 0 ? st->top_genres[0] : "暂无";
    snprintf(out_buf, out_sz,
             "%s %s真实收听 %d 分 %d 秒（%d 次），累计完播 %d 次，当前收藏 %d 首。最常听曲目《%s》，主偏好风格：%s。%s",
             u->display_name, span, sec / 60, sec % 60, plays, st->complete_plays,
             u->fav_count, top_title, top_g,
             st->sparse_data ? "（样本较少，属初步报告）" : "");
}

void rec_build_local_dj_intro(const MediaLibrary *lib, const GeneratedPlaylist *pl,
                              char *out_buf, size_t out_sz)
{
    if (!pl || pl->count == 0) {
        snprintf(out_buf, out_sz, "AI DJ：当前歌单为空，请先生成或选择一首歌曲开始播放。");
        return;
    }
    int idx0 = library_find_track_by_id(lib, pl->track_ids[0]);
    const char *t0 = idx0 >= 0 ? lib->tracks[idx0].title : pl->track_ids[0];
    snprintf(out_buf, out_sz,
             "AI DJ（本地缓存导语）：欢迎收听「%s」，共 %d 首（总时长 %d 分 %d 秒）。开场曲为《%s》，理由：%s。",
             pl->title, pl->count, pl->total_duration_sec / 60, pl->total_duration_sec % 60,
             t0, pl->reasons[0]);
}

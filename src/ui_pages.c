#include "ui_pages.h"
#include "lcd_gfx.h"
#include "font_utf8.h"
#include "recommender.h"
#include "ai_client.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *GENRE_FILTERS[] = {
    "全部", "纯音乐", "Lo-Fi", "民谣", "流行", "电子", "爵士", "氛围", "国风", "摇滚"
};
#define GENRE_FILTER_CNT 10

static const char *PHOTO_THEMES[] = {"校园回忆", "旅行", "夜景", "日常", "聚会"};
#define PHOTO_THEME_CNT 5

static int hit(int x, int y, int rx, int ry, int rw, int rh)
{
    return (x >= rx && x < rx + rw && y >= ry && y < ry + rh);
}

static void set_toast(AppContext *ctx, const char *msg)
{
    snprintf(ctx->toast, sizeof(ctx->toast), "%s", msg ? msg : "");
    ctx->toast_ttl = 3.0;
    ctx->dirty = 1;
}

/* ==================== 旗舰级 UI 公共绘制原语 ==================== */

static void draw_backdrop(ThemePalette pal, ThemeMode mode)
{
    static uint32_t g_bg_cache[LCD_W * LCD_H];
    static int g_bg_cached_mode = -1;
    uint32_t *bb = gfx_backbuffer();
    if (g_bg_cached_mode != (int)mode) {
        gfx_fill_vgrad(0, 0, LCD_W, LCD_H, pal.bg_top, pal.bg_bot);
        if (mode == THEME_DARK) {
            gfx_draw_radial_glow(130, 120, 230, pal.glow1, 46);
            gfx_draw_radial_glow(670, 390, 250, pal.glow2, 38);
        } else {
            gfx_draw_radial_glow(140, 110, 220, pal.glow1, 55);
            gfx_draw_radial_glow(680, 390, 240, pal.glow2, 42);
        }
        if (bb) memcpy(g_bg_cache, bb, sizeof(g_bg_cache));
        g_bg_cached_mode = (int)mode;
    } else if (bb) {
        memcpy(bb, g_bg_cache, sizeof(g_bg_cache));
    }
}

static void draw_glass_card(int x, int y, int w, int h, int r, ThemePalette pal, int with_shadow)
{
    if (with_shadow) {
        gfx_draw_soft_shadow(x, y, w, h, r, 6, 48);
    }
    gfx_fill_round_rect_grad(x, y, w, h, r, pal.card, pal.card_bot, 1);
    gfx_draw_round_rect(x, y, w, h, r, pal.border);
}

static void draw_pill_btn(int x, int y, int w, int h, int r, GfxIcon icon,
                          const char *label, uint32_t c_top, uint32_t c_bot,
                          uint32_t border, uint32_t fg, int font_sz)
{
    gfx_fill_round_rect_grad(x, y, w, h, r, c_top, c_bot, 1);
    if (border != c_top) {
        gfx_draw_round_rect(x, y, w, h, r, border);
    }
    int tw = label ? font_measure_width(label, font_sz) : 0;
    int icon_gap = (icon != ICON_NONE && label && label[0]) ? 20 : 0;
    int total_w = tw + icon_gap + (icon != ICON_NONE && (!label || !label[0]) ? 14 : 0);
    int sx = x + (w - total_w) / 2;
    if (sx < x + 6) sx = x + 6;
    if (icon != ICON_NONE) {
        int icx = (!label || !label[0]) ? (x + w / 2) : (sx + 8);
        gfx_draw_icon(icon, icx, y + h / 2, font_sz >= 20 ? 16 : 14, fg);
        sx += 20;
    }
    if (label && label[0]) {
        int max_lw = x + w - 4 - sx;
        font_draw_text_clipped(sx, y + (h - font_sz) / 2, max_lw, label, font_sz, fg);
    }
}

static void draw_bento_card(int x, int y, int w, int h, GfxIcon icon, uint32_t accent_col,
                            const char *title, const char *sub, ThemePalette pal)
{
    draw_glass_card(x, y, w, h, 12, pal, 1);
    gfx_fill_round_rect(x + 14, y, 40, 3, 1, accent_col);
    gfx_fill_round_rect_alpha(x + 14, y + 16, 36, 36, 10, accent_col, 38);
    gfx_draw_round_rect(x + 14, y + 16, 36, 36, 10, accent_col);
    gfx_draw_icon(icon, x + 32, y + 34, 18, accent_col);

    if (w < 160) {
        /* 紧凑竖卡：图标在顶部，标题与副标题独占全宽 */
        font_draw_text_clipped(x + 14, y + 62, w - 24, title, 16, pal.text);
        font_draw_text_clipped(x + 14, y + 88, w - 24, sub, 16, pal.text_dim);
    } else {
        font_draw_text_clipped(x + 60, y + 20, w - 70, title, 16, pal.text);
        font_draw_text_clipped(x + 14, y + 66, w - 28, sub, 16, pal.text_dim);
    }
    gfx_fill_circle_alpha(x + w - 16, y + h - 16, 3, accent_col, 160);
}

static void draw_progress_track(int x, int y, int w, int h, int ratio_0_1000,
                                uint32_t bg_col, uint32_t c0, uint32_t c1, int with_knob)
{
    if (ratio_0_1000 < 0) ratio_0_1000 = 0;
    if (ratio_0_1000 > 1000) ratio_0_1000 = 1000;
    gfx_fill_round_rect(x, y, w, h, h / 2, bg_col);
    int fw = (w * ratio_0_1000) / 1000;
    if (fw > 0) {
        if (fw < h) fw = h;
        gfx_fill_hgrad(x + 1, y + 1, fw - 2, h - 2, c0, c1);
    }
    if (with_knob) {
        int kx = x + fw;
        if (kx < x + h / 2) kx = x + h / 2;
        if (kx > x + w - h / 2) kx = x + w - h / 2;
        gfx_fill_circle_alpha(kx, y + h / 2, h / 2 + 5, c1, 80);
        gfx_fill_circle(kx, y + h / 2, h / 2 + 2, 0x00FFFFFF);
    }
}

/* ==================== 业务与播控逻辑 ==================== */

static void sync_player_context(AppContext *ctx)
{
    UserProfile *u = userdata_active(&ctx->store);
    player_set_session_context(u->id, u->is_test_mode);
}

static void load_track_sidecars(AppContext *ctx, int track_idx)
{
    if (track_idx < 0 || track_idx >= ctx->lib.track_count) return;
    const Track *t = &ctx->lib.tracks[track_idx];
    char wf_dir[300];
    snprintf(wf_dir, sizeof(wf_dir), "%s/data/waveforms", ctx->base_dir);
    player_request_waveform_async(t, wf_dir);
    for (int b = 0; b < WAVE_BANDS; b++) {
        ctx->vis_bars[b] = 0.0f;
        ctx->vis_peaks[b] = 0.0f;
    }
    ctx->cur_lyric_count = library_load_lrc(t->lrc_path, ctx->cur_lyrics, MAX_LYRIC_LINES);
}

static void record_listen_event(AppContext *ctx, const ListenEvent *ev)
{
    if (!ev || !ev->track_id[0]) return;
    userdata_append_event(&ctx->store, ev);
}

static void play_track_idx(AppContext *ctx, int track_idx, int start_sec)
{
    if (track_idx < 0 || track_idx >= ctx->lib.track_count) {
        set_toast(ctx, "曲目不存在或曲库为空");
        return;
    }
    ListenEvent prev_ev;
    player_stop(END_SKIP_MANUAL, &prev_ev);
    record_listen_event(ctx, &prev_ev);

    sync_player_context(ctx);
    UserProfile *u = userdata_active(&ctx->store);
    ctx->cur_track_idx = track_idx;
    load_track_sidecars(ctx, track_idx);

    if (player_start_audio(&ctx->lib.tracks[track_idx], start_sec, u->volume) == 0) {
        snprintf(u->last_track_id, sizeof(u->last_track_id), "%s", ctx->lib.tracks[track_idx].id);
        u->last_pos_sec = start_sec;
        userdata_save_profile(&ctx->store, ctx->store.active_user_idx);
        char msg[160];
        snprintf(msg, sizeof(msg), "正在播放: %s", ctx->lib.tracks[track_idx].title);
        set_toast(ctx, msg);
    } else {
        set_toast(ctx, "音频启动失败，请检查文件与播放器");
    }
    ctx->dirty = 1;
}

static void play_generated_playlist(AppContext *ctx, const GeneratedPlaylist *pl)
{
    if (!pl || pl->count <= 0) {
        set_toast(ctx, "歌单为空，无法播放");
        return;
    }
    ctx->active_queue_len = 0;
    for (int i = 0; i < pl->count && ctx->active_queue_len < MAX_PLAYLIST_ITEMS; i++) {
        int idx = library_find_track_by_id(&ctx->lib, pl->track_ids[i]);
        if (idx >= 0) ctx->active_queue[ctx->active_queue_len++] = idx;
    }
    if (ctx->active_queue_len == 0) {
        set_toast(ctx, "歌单中无有效本地曲目");
        return;
    }
    ctx->active_queue_pos = 0;
    play_track_idx(ctx, ctx->active_queue[0], 0);
}

static void play_next_in_context(AppContext *ctx, int step)
{
    UserProfile *u = userdata_active(&ctx->store);

    if (ctx->page == PAGE_RADIO && ctx->radio.queue_count > 0) {
        ctx->radio.queue_pos = (ctx->radio.queue_pos + step + ctx->radio.queue_count) % ctx->radio.queue_count;
        int tidx = ctx->radio.queue_indices[ctx->radio.queue_pos];
        snprintf(ctx->radio.current_reason, sizeof(ctx->radio.current_reason), "%s",
                 ctx->radio.queue_reasons[ctx->radio.queue_pos]);
        play_track_idx(ctx, tidx, 0);
        return;
    }

    if (ctx->active_queue_len > 0) {
        if (u->play_mode == MODE_SINGLE && step == 1) {
            play_track_idx(ctx, ctx->active_queue[ctx->active_queue_pos], 0);
            return;
        }
        if (u->play_mode == MODE_SHUFFLE && ctx->active_queue_len > 1) {
            ctx->active_queue_pos = (ctx->active_queue_pos + 1 + (rand() % (ctx->active_queue_len - 1))) % ctx->active_queue_len;
        } else {
            ctx->active_queue_pos = (ctx->active_queue_pos + step + ctx->active_queue_len) % ctx->active_queue_len;
        }
        play_track_idx(ctx, ctx->active_queue[ctx->active_queue_pos], 0);
        return;
    }

    if (ctx->lib.track_count > 0) {
        if (u->play_mode == MODE_SINGLE && step == 1) {
            play_track_idx(ctx, ctx->cur_track_idx, 0);
        } else if (u->play_mode == MODE_SHUFFLE && ctx->lib.track_count > 1) {
            int n = (ctx->cur_track_idx + 1 + (rand() % (ctx->lib.track_count - 1))) % ctx->lib.track_count;
            play_track_idx(ctx, n, 0);
        } else {
            int n = (ctx->cur_track_idx + step + ctx->lib.track_count) % ctx->lib.track_count;
            play_track_idx(ctx, n, 0);
        }
    }
}

static void switch_page(AppContext *ctx, PageId next_page)
{
    if (ctx->page == PAGE_VIDEO && next_page != PAGE_VIDEO) {
        ListenEvent ev;
        player_stop(END_STOP_EXIT, &ev);
    }
    if (ctx->page == PAGE_MUSIC_PHOTO && next_page != PAGE_MUSIC_PHOTO) {
        ctx->mp_playing = 0;
    }
    ai_client_invalidate_inflight();
    ctx->page = next_page;
    ctx->dirty = 1;
}

static void refresh_local_taste(AppContext *ctx)
{
    UserStats st;
    rec_compute_stats(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &st);
    const UserProfile *u = userdata_active_const(&ctx->store);
    rec_build_local_taste_summary(&ctx->lib, u, &st, ctx->taste_ai_text, sizeof(ctx->taste_ai_text));
    snprintf(ctx->taste_source_label, sizeof(ctx->taste_source_label), "本地规则统计");
}

static void refresh_report_view(AppContext *ctx)
{
    UserStats st;
    rec_compute_stats(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &st);
    const UserProfile *u = userdata_active_const(&ctx->store);
    rec_build_report_summary(&ctx->lib, u, &st, ctx->report_weekly,
                             ctx->report_ai_text, sizeof(ctx->report_ai_text));

    const GeneratedPlaylist *pl = ctx->nl_has_result ? &ctx->nl_playlist : &ctx->dual_playlist;
    char key[128];
    snprintf(key, sizeof(key), "%s_%d_%s", u->id, pl->count, pl->count > 0 ? pl->track_ids[0] : "none");
    if (ai_client_load_dj_cache(key, ctx->report_dj_text, sizeof(ctx->report_dj_text)) == 0) {
        snprintf(ctx->report_dj_src, sizeof(ctx->report_dj_src), "命中本地缓存");
    } else {
        rec_build_local_dj_intro(&ctx->lib, pl, ctx->report_dj_text, sizeof(ctx->report_dj_text));
        ai_client_save_dj_cache(key, ctx->report_dj_text);
        snprintf(ctx->report_dj_src, sizeof(ctx->report_dj_src), "本地规则生成并缓存");
    }
}

void ui_init(AppContext *ctx, const char *base_dir)
{
    memset(ctx, 0, sizeof(*ctx));
    snprintf(ctx->base_dir, sizeof(ctx->base_dir), "%s", base_dir);
    ctx->page = PAGE_HOME;
    ctx->photo_auto = 0;

    library_scan(&ctx->lib, base_dir);
    char data_dir[300];
    snprintf(data_dir, sizeof(data_dir), "%s/data", base_dir);
    userdata_init(&ctx->store, data_dir);

    UserProfile *u = userdata_active(&ctx->store);
    int last_idx = library_find_track_by_id(&ctx->lib, u->last_track_id);
    ctx->cur_track_idx = last_idx >= 0 ? last_idx : 0;
    if (ctx->lib.track_count > 0) load_track_sidecars(ctx, ctx->cur_track_idx);

    snprintf(ctx->nl_query, sizeof(ctx->nl_query), "给我安排半小时适合写作业的音乐，尽量少人声，不要刚听过的");
    rec_nl_playlist_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx,
                          ctx->nl_query, NULL, &ctx->nl_playlist);
    ctx->nl_has_result = 1;

    ctx->radio.mode = RADIO_FAMILIAR;
    snprintf(ctx->radio.scene_tag, sizeof(ctx->radio.scene_tag), "学习");
    rec_radio_build_queue(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &ctx->radio);

    ctx->dual_bias = DUAL_BALANCED;
    rec_dual_playlist_local(&ctx->lib, &ctx->store, ctx->dual_bias, &ctx->dual_playlist,
                            ctx->dual_summary, sizeof(ctx->dual_summary));

    ctx->mp_theme_idx = 0;
    rec_photo_music_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx,
                          PHOTO_THEMES[ctx->mp_theme_idx], "", &ctx->mp_playlist);

    refresh_local_taste(ctx);
    refresh_report_view(ctx);
    sync_player_context(ctx);
    ctx->dirty = 1;
}

/* ==================== 12 大页面高定渲染 ==================== */

static void draw_topbar(AppContext *ctx, ThemePalette pal, const char *title)
{
    gfx_fill_round_rect_alpha(0, 0, LCD_W, 44, 0, pal.topbar, 230);
    gfx_fill_rect(0, 44, LCD_W, 1, pal.border);

    if (ctx->page == PAGE_HOME) {
        draw_pill_btn(8, 7, 82, 30, 15, ICON_THEME,
                      userdata_active(&ctx->store)->theme == THEME_DARK ? "深色" : "浅色",
                      0x001E293B, 0x00172033, 0x00334155, 0x00E2E8F0, 16);
    } else {
        draw_pill_btn(8, 7, 82, 30, 15, ICON_BACK, "首页",
                      pal.accent, pal.accent_end, pal.accent, 0x00FFFFFF, 16);
    }

    gfx_fill_circle(102, 22, 4, pal.accent_end);
    font_draw_text_clipped(112, 10, 194, title, 24, 0x00F8FAFC);

    /* 中部磨砂迷你播放胶囊 */
    PlayerStatus pst = player_get_status();
    char mini[64];
    if (pst.is_playing && pst.kind == MEDIA_AUDIO && ctx->cur_track_idx < ctx->lib.track_count) {
        snprintf(mini, sizeof(mini), "%s %s", pst.is_paused ? "已暂停" : "播放中",
                 ctx->lib.tracks[ctx->cur_track_idx].title);
    } else if (pst.is_playing && pst.kind == MEDIA_VIDEO) {
        snprintf(mini, sizeof(mini), "视频播放中");
    } else {
        snprintf(mini, sizeof(mini), "待机 · 音乐中心");
    }
    draw_pill_btn(310, 7, 200, 30, 15, ICON_MUSIC, mini,
                  0x00182238, 0x00131B2E, 0x002E3F60, 0x00CBD5E1, 16);

    UserProfile *u = userdata_active(&ctx->store);
    draw_pill_btn(518, 7, 86, 30, 15, ICON_USERS, u->display_name,
                  pal.accent2, pal.accent2_end, pal.accent2, 0x00FFFFFF, 16);

    draw_pill_btn(610, 7, 82, 30, 15, ICON_NONE,
                  u->is_test_mode ? "测试中" : "正式版",
                  u->is_test_mode ? pal.warn : 0x001E293B,
                  u->is_test_mode ? 0x00B45309 : 0x00172033,
                  u->is_test_mode ? pal.warn : 0x00334155, 0x00FFFFFF, 16);

    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    char clk[16];
    snprintf(clk, sizeof(clk), "%02d:%02d:%02d", tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    font_draw_text(704, 14, clk, 16, 0x00E2E8F0);
}

static void render_home(AppContext *ctx, ThemePalette pal)
{
    draw_topbar(ctx, pal, "智能多媒体终端");

    /* === 左栏 (x=14..274)：旗舰级多媒体座舱卡 === */
    /* 1. 音乐中心 Hero 大卡 (14, 56, 260, 190) */
    draw_glass_card(14, 56, 260, 190, 14, pal, 1);
    gfx_fill_round_rect(28, 56, 56, 3, 1, pal.accent);

    const Track *ct = (ctx->lib.track_count > 0 && ctx->cur_track_idx < ctx->lib.track_count)
                      ? &ctx->lib.tracks[ctx->cur_track_idx] : NULL;
    gfx_draw_album_art(28, 72, 74, 74, 12, ctx->cur_track_idx, ct ? ct->genre : NULL);
    font_draw_text(112, 72, "音乐中心", 16, pal.accent_end);
    font_draw_text_clipped(112, 96, 150, ct ? ct->title : "暂无曲目", 16, pal.text);
    char sub_m[64];
    if (ct) snprintf(sub_m, sizeof(sub_m), "%s · %s", ct->artist, ct->genre);
    else snprintf(sub_m, sizeof(sub_m), "请先扫描本地曲库");
    font_draw_text_clipped(112, 120, 150, sub_m, 16, pal.text_dim);

    PlayerStatus pst = player_get_status();
    int pr = (ct && ct->duration_sec > 0) ? (int)((pst.pos_sec * 1000.0) / ct->duration_sec) : 220;
    draw_progress_track(28, 162, 232, 8, pr, pal.pill_bg, pal.accent, pal.accent_end, 0);
    draw_pill_btn(28, 186, 232, 42, 12, pst.is_playing ? ICON_PAUSE : ICON_PLAY,
                  "进入音乐控制台", pal.accent, pal.accent_end, pal.accent, 0x00FFFFFF, 16);

    /* 2. 相册 & 视频双子卡 (y=256, h=140) */
    char p_sub[32], v_sub[32];
    snprintf(p_sub, sizeof(p_sub), "%d张轮播图", ctx->lib.photo_count);
    snprintf(v_sub, sizeof(v_sub), "%d个内嵌视频", ctx->lib.video_count);
    draw_bento_card(14, 256, 124, 140, ICON_PHOTO, pal.accent2, "智能相册", p_sub, pal);
    draw_bento_card(150, 256, 124, 140, ICON_VIDEO, pal.warn, "视频播放", v_sub, pal);

    /* 3. 底部工具按钮 (y=408, h=56) */
    draw_pill_btn(14, 408, 124, 56, 12, ICON_TEAM, "团队介绍",
                  pal.card, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(150, 408, 124, 56, 12, ICON_SETTINGS, "系统设置",
                  pal.card, pal.card_bot, pal.border, pal.text, 16);

    /* === 右栏 (x=288..786)：六大 AI 个性化音乐 Bento Grid === */
    gfx_draw_icon(ICON_SPARKLE, 298, 67, 16, pal.accent_end);
    font_draw_text(312, 59, "AI 个性化音乐引擎", 16, pal.text);

    char cfg_sum[256];
    ai_client_get_config_summary(cfg_sum, sizeof(cfg_sum));
    int is_ai_en = (strstr(cfg_sum, "启用:是") != NULL);
    int has_key = (strstr(cfg_sum, "密钥:已设置") != NULL);
    const char *ai_badge = (is_ai_en && has_key) ? "AI 就绪 (deepseek-flash)"
                         : (is_ai_en ? "deepseek-flash (待设密钥)" : "本地规则引擎");
    draw_pill_btn(540, 54, 246, 26, 13, ICON_NONE, ai_badge,
                  (is_ai_en && has_key) ? pal.ok : pal.card_alt,
                  (is_ai_en && has_key) ? 0x00059669 : pal.card_bot,
                  (is_ai_en && has_key) ? pal.ok : (is_ai_en ? pal.accent_end : pal.border),
                  (is_ai_en && has_key) ? 0x00FFFFFF : pal.text_dim, 16);

    /* 2x3 Bento Cards */
    draw_bento_card(288, 88, 242, 118, ICON_SPARKLE, 0x006366F1,
                    "1. AI 口味分析", "真实统计 · 画像解读", pal);
    draw_bento_card(544, 88, 242, 118, ICON_MUSIC, 0x0006B6D4,
                    "2. 自然语言歌单", "条件选曲 · 多轮微调", pal);
    draw_bento_card(288, 218, 242, 118, ICON_RADIO, 0x00EC4899,
                    "3. 私人反馈电台", "喜欢/减少/换风实时变", pal);
    draw_bento_card(544, 218, 242, 118, ICON_USERS, 0x0010B981,
                    "4. 双人共同歌单", "A/B隔离 · 权重调节", pal);
    draw_bento_card(288, 348, 242, 116, ICON_LINK, 0x00F59E0B,
                    "5. 音乐相册联动", "主题配乐 · 同步轮播", pal);
    draw_bento_card(544, 348, 242, 116, ICON_CHART, 0x0038BDF8,
                    "6. 报告 & AI DJ", "导出大图 · 导语缓存", pal);
}

static void render_photo(AppContext *ctx, ThemePalette pal)
{
    draw_topbar(ctx, pal, "智能相册浏览");
    draw_glass_card(14, 54, 580, 410, 14, pal, 1);

    if (ctx->lib.photo_count > 0) {
        const PhotoItem *ph = &ctx->lib.photos[ctx->photo_idx];
        if (gfx_draw_bmp_rect(ph->file_path, 22, 62, 564, 338) != 0) {
            font_draw_text(210, 220, "图片文件读取失败", 24, pal.danger);
        }
        /* 图框下方独立说明条 + 分页指示点（避免遮挡原图底部说明） */
        char cap[160];
        snprintf(cap, sizeof(cap), "[%d/%d] %s  ·  主题: %s",
                 ctx->photo_idx + 1, ctx->lib.photo_count, ph->title, ph->theme);
        font_draw_text_clipped(26, 410, 556, cap, 16, pal.text);

        int dot_start = 304 - (ctx->lib.photo_count * 18) / 2;
        for (int i = 0; i < ctx->lib.photo_count; i++) {
            int dx = dot_start + i * 18;
            if (i == ctx->photo_idx) {
                gfx_fill_round_rect(dx - 4, 438, 16, 8, 4, pal.accent_end);
            } else {
                gfx_fill_circle(dx + 4, 442, 4, pal.border_hi);
            }
        }
    } else {
        font_draw_text(210, 220, "未找到相册图片", 24, pal.warn);
    }

    /* 保持与 test_suite 一致的触控坐标框 */
    draw_pill_btn(608, 56, 176, 48, 12, ICON_PREV, "上一张",
                  pal.card, pal.card_bot, pal.border_hi, pal.text, 16);
    draw_pill_btn(608, 114, 176, 48, 12, ICON_NEXT, "下一张",
                  pal.card, pal.card_bot, pal.border_hi, pal.text, 16);
    draw_pill_btn(608, 180, 176, 48, 12, ctx->photo_auto ? ICON_PAUSE : ICON_PLAY,
                  ctx->photo_auto ? "自动轮播: 开" : "自动轮播: 关",
                  ctx->photo_auto ? pal.ok : pal.card,
                  ctx->photo_auto ? 0x00059669 : pal.card_bot,
                  ctx->photo_auto ? pal.ok : pal.border,
                  ctx->photo_auto ? 0x00FFFFFF : pal.text, 16);

    char iv[48];
    snprintf(iv, sizeof(iv), "间隔: %d 秒", userdata_active(&ctx->store)->slide_interval_sec);
    draw_pill_btn(608, 238, 176, 48, 12, ICON_NONE, iv,
                  pal.card, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(608, 304, 176, 48, 12, ICON_LINK, "音乐相册联动",
                  pal.accent2, pal.accent2_end, pal.accent2, 0x00FFFFFF, 16);
    draw_pill_btn(608, 414, 176, 52, 12, ICON_BACK, "返回首页",
                  pal.accent, pal.accent_end, pal.accent, 0x00FFFFFF, 16);
}

static int build_music_list_indices(AppContext *ctx, int *out_idx, int max_out)
{
    const UserProfile *u = userdata_active_const(&ctx->store);
    if (ctx->music_tab == 0) {
        return library_filter_tracks(&ctx->lib, ctx->music_search,
                                     GENRE_FILTERS[ctx->music_genre_idx], out_idx, max_out);
    } else if (ctx->music_tab == 1) {
        int cnt = 0;
        for (int i = 0; i < u->fav_count && cnt < max_out; i++) {
            int idx = library_find_track_by_id(&ctx->lib, u->fav_ids[i]);
            if (idx >= 0) out_idx[cnt++] = idx;
        }
        return cnt;
    } else if (ctx->music_tab == 2) {
        int cnt = 0;
        for (int i = ctx->store.event_count - 1; i >= 0 && cnt < max_out; i--) {
            if (ctx->store.events[i].is_test_mode) continue;
            int idx = library_find_track_by_id(&ctx->lib, ctx->store.events[i].track_id);
            if (idx >= 0) out_idx[cnt++] = idx;
        }
        return cnt;
    } else {
        int cnt = 0;
        if (u->playlist_count > 0) {
            const CustomPlaylist *pl = &u->playlists[0];
            for (int i = 0; i < pl->count && cnt < max_out; i++) {
                int idx = library_find_track_by_id(&ctx->lib, pl->track_ids[i]);
                if (idx >= 0) out_idx[cnt++] = idx;
            }
        }
        return cnt;
    }
}

static void render_music(AppContext *ctx, ThemePalette pal)
{
    draw_topbar(ctx, pal, "Hi-Fi 音乐中心");
    const UserProfile *u = userdata_active_const(&ctx->store);
    PlayerStatus pst = player_get_status();

    /* 左栏：歌单抽屉 */
    draw_glass_card(10, 48, 310, 420, 12, pal, 1);
    const char *tabs[4] = {"全部", "收藏", "历史", "自建"};
    for (int i = 0; i < 4; i++) {
        draw_pill_btn(14 + i * 76, 52, 72, 28, 8, ICON_NONE, tabs[i],
                      ctx->music_tab == i ? pal.accent : pal.card_alt,
                      ctx->music_tab == i ? pal.accent_end : pal.card_bot,
                      ctx->music_tab == i ? pal.accent : pal.border,
                      ctx->music_tab == i ? 0x00FFFFFF : pal.text, 16);
    }

    char gbtn[48];
    snprintf(gbtn, sizeof(gbtn), "风格:%s", GENRE_FILTERS[ctx->music_genre_idx]);
    draw_pill_btn(14, 86, 148, 30, 8, ICON_NONE, gbtn,
                  pal.card_alt, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(168, 86, 146, 30, 8, ICON_NONE,
                  ctx->music_search[0] ? ctx->music_search : "重扫曲库",
                  pal.card_alt, pal.card_bot, pal.border, pal.text_dim, 16);

    int list_idx[MAX_TRACKS];
    int list_cnt = build_music_list_indices(ctx, list_idx, MAX_TRACKS);
    int per_page = 8;
    int max_page = list_cnt > 0 ? (list_cnt - 1) / per_page : 0;
    if (ctx->music_page_idx > max_page) ctx->music_page_idx = max_page;
    int start = ctx->music_page_idx * per_page;

    for (int r = 0; r < per_page; r++) {
        int pos = start + r;
        int ry = 122 + r * 37;
        if (pos < list_cnt) {
            const Track *t = &ctx->lib.tracks[list_idx[pos]];
            int is_cur = (list_idx[pos] == ctx->cur_track_idx);
            if (is_cur) {
                gfx_fill_round_rect_grad(14, ry, 300, 33, 8, pal.accent, pal.accent_end, 1);
                gfx_fill_round_rect(14, ry + 6, 4, 21, 2, 0x00FFFFFF);
            } else {
                gfx_fill_round_rect(14, ry, 300, 33, 8, pal.card_alt);
            }
            if (userdata_is_fav(u, t->id)) {
                gfx_draw_icon(ICON_HEART, 27, ry + 16, 12, is_cur ? 0x00FFE4E6 : pal.danger);
            } else {
                gfx_fill_circle(27, ry + 16, 2, is_cur ? 0x00FFFFFF : pal.text_muted);
            }
            font_draw_text_clipped(38, ry + 8, 224, t->title, 16, is_cur ? 0x00FFFFFF : pal.text);
            char dur[16];
            snprintf(dur, sizeof(dur), "%02d:%02d", t->duration_sec / 60, t->duration_sec % 60);
            font_draw_text(266, ry + 8, dur, 16, is_cur ? 0x00E0F2FE : pal.text_muted);
        }
    }
    draw_pill_btn(14, 426, 94, 34, 8, ICON_PREV, "上页", pal.card_alt, pal.card_bot, pal.border, pal.text, 16);
    char pg_lbl[32];
    snprintf(pg_lbl, sizeof(pg_lbl), "%d / %d", ctx->music_page_idx + 1, max_page + 1);
    font_draw_text(136, 434, pg_lbl, 16, pal.text_dim);
    draw_pill_btn(220, 426, 94, 34, 8, ICON_NEXT, "下页", pal.card_alt, pal.card_bot, pal.border, pal.text, 16);

    /* 右栏：Hi-Fi 舞台 */
    draw_glass_card(328, 48, 460, 420, 14, pal, 1);

    if (ctx->lib.track_count > 0 && ctx->cur_track_idx < ctx->lib.track_count) {
        const Track *ct = &ctx->lib.tracks[ctx->cur_track_idx];
        /* 专辑封面 + 曲目信息 */
        gfx_draw_album_art(344, 60, 68, 68, 12, ctx->cur_track_idx, ct->genre);
        font_draw_text_clipped(424, 58, 348, ct->title, 24, pal.text);
        char meta[128];
        snprintf(meta, sizeof(meta), "%s · %s · %s · %d BPM",
                 ct->artist, ct->genre, ct->mood, ct->bpm);
        font_draw_text_clipped(424, 88, 348, meta, 16, pal.text_dim);
        font_draw_text(424, 110, strcmp(ct->source, "builtin_demo") == 0 ? "来源: 内置示例曲库" : "来源: 本地文件",
                       16, pal.accent_end);

        /* 功能操作胶囊 */
        draw_pill_btn(344, 138, 92, 28, 14, ICON_HEART, userdata_is_fav(u, ct->id) ? "已藏" : "收藏",
                      userdata_is_fav(u, ct->id) ? pal.danger : pal.card_alt,
                      userdata_is_fav(u, ct->id) ? 0x00BE123C : pal.card_bot,
                      userdata_is_fav(u, ct->id) ? pal.danger : pal.border, 0x00FFFFFF, 16);
        draw_pill_btn(444, 138, 104, 28, 14, ICON_NONE, "+自建歌单",
                      pal.card_alt, pal.card_bot, pal.border, pal.text, 16);

        char tmr[48];
        if (ctx->sleep_timer_sec > 0) {
            int rem = ctx->sleep_timer_sec - (int)ctx->sleep_elapsed_sec;
            if (rem < 0) rem = 0;
            snprintf(tmr, sizeof(tmr), "定时:%ds", rem);
        } else {
            snprintf(tmr, sizeof(tmr), "定时停止");
        }
        draw_pill_btn(556, 138, 110, 28, 14, ICON_NONE, tmr,
                      ctx->sleep_timer_sec ? pal.warn : pal.card_alt,
                      ctx->sleep_timer_sec ? 0x00B45309 : pal.card_bot,
                      pal.border, ctx->sleep_timer_sec ? 0x00FFFFFF : pal.text, 16);
        draw_pill_btn(674, 138, 98, 28, 14, ICON_NONE, "断点续播",
                      pal.accent2, pal.accent2_end, pal.accent2, 0x00FFFFFF, 16);

        /* 真实 PCM 8频段平滑渐变频谱舞台 (10Hz异步采样 + 帧间线性插值 + 峰值回落) */
        gfx_fill_round_rect_alpha(344, 174, 428, 66, 10, 0x00070B14, 160);
        gfx_draw_round_rect(344, 174, 428, 66, 10, pal.border);
        if (player_is_waveform_ready(ct->id)) {
            font_draw_text(354, 178, "真实PCM 8频段能量谱 (10Hz平滑)", 16, pal.text_muted);
            uint8_t static_bands[WAVE_BANDS] = {0};
            int use_static = 1;
            for (int b = 0; b < WAVE_BANDS; b++) {
                if (ctx->vis_bars[b] > 0.2f || ctx->vis_peaks[b] > 0.2f) {
                    use_static = 0;
                    break;
                }
            }
            if (use_static) {
                double qpos = (pst.is_playing && pst.kind == MEDIA_AUDIO && pst.pos_sec > 0.0) ? pst.pos_sec : 2.5;
                player_get_spectrum_at(ct->id, qpos, static_bands);
            }
            for (int b = 0; b < WAVE_BANDS; b++) {
                float fval = use_static ? (float)static_bands[b] : ctx->vis_bars[b];
                float fpeak = use_static ? (float)static_bands[b] : ctx->vis_peaks[b];
                int bh = (int)((fval * 38.0f) / 100.0f);
                if (bh < 5) bh = 5;
                if (bh > 38) bh = 38;
                int pk = (int)((fpeak * 38.0f) / 100.0f);
                if (pk < bh) pk = bh;
                if (pk > 38) pk = 38;
                int bx = 360 + b * 51;
                if (pst.is_playing && !pst.is_paused) {
                    gfx_fill_vgrad(bx, 234 - bh, 32, bh, pal.accent_end, pal.accent);
                    gfx_fill_rect(bx, 232 - pk, 32, 2, 0x00FFFFFF);
                } else {
                    gfx_fill_round_rect(bx, 234 - bh, 32, bh, 3, pal.border_hi);
                    gfx_fill_rect(bx, 232 - pk, 32, 2, pal.text_muted);
                }
            }
        } else {
            font_draw_text(356, 198, "后台解析真实PCM频谱中，播放不中断...", 16, pal.text_dim);
        }

        /* 同步 LRC 歌词卡 */
        gfx_fill_round_rect_alpha(344, 246, 428, 44, 8, pal.card_alt, 170);
        int lyr_idx = -1;
        const char *lrc_now = library_active_lyric(ctx->cur_lyrics, ctx->cur_lyric_count,
                                                   (int)(pst.pos_sec * 1000.0), &lyr_idx);
        font_draw_text_clipped(354, 250, 408, lrc_now[0] ? lrc_now : "暂无同步歌词 (.lrc)", 16, pal.accent_end);
        if (lyr_idx >= 0 && lyr_idx + 1 < ctx->cur_lyric_count) {
            font_draw_text_clipped(354, 270, 408, ctx->cur_lyrics[lyr_idx + 1].text, 16, pal.text_dim);
        }

        /* 进度条 (x=470..770) */
        int cur_s = (int)pst.pos_sec;
        int tot_s = ct->duration_sec > 0 ? ct->duration_sec : 1;
        if (cur_s > tot_s) cur_s = tot_s;
        char tstr[40];
        snprintf(tstr, sizeof(tstr), "%02d:%02d / %02d:%02d", cur_s / 60, cur_s % 60, tot_s / 60, tot_s % 60);
        font_draw_text(344, 298, tstr, 16, pal.text_dim);
        draw_progress_track(470, 302, 300, 10, (cur_s * 1000) / tot_s,
                            pal.pill_bg, pal.accent, pal.accent_end, 1);

        /* 播放控制栏 */
        draw_pill_btn(344, 326, 98, 46, 12, ICON_PREV, "上首", pal.card_alt, pal.card_bot, pal.border, pal.text, 16);
        draw_pill_btn(450, 326, 114, 46, 23,
                      (pst.is_playing && !pst.is_paused) ? ICON_PAUSE : ICON_PLAY,
                      (pst.is_playing && !pst.is_paused) ? "暂停" : "播放",
                      pal.accent, pal.accent_end, pal.accent, 0x00FFFFFF, 16);
        draw_pill_btn(572, 326, 98, 46, 12, ICON_NEXT, "下首", pal.card_alt, pal.card_bot, pal.border, pal.text, 16);
        const char *mnames[3] = {"顺序", "单曲", "随机"};
        draw_pill_btn(678, 326, 94, 46, 12, ICON_NONE, mnames[u->play_mode],
                      pal.card_alt, pal.card_bot, pal.border, pal.text, 16);

        /* 音量滑块 */
        draw_pill_btn(344, 386, 82, 42, 10, ICON_NONE, "音量 -", pal.card_alt, pal.card_bot, pal.border, pal.text, 16);
        draw_progress_track(436, 400, 240, 12, u->volume * 10, pal.pill_bg, pal.ok, pal.accent2_end, 1);
        char vstr[24];
        snprintf(vstr, sizeof(vstr), "音量 %d%%", u->volume);
        font_draw_text(526, 420, vstr, 16, pal.text_dim);
        draw_pill_btn(686, 386, 86, 42, 10, ICON_NONE, "音量 +", pal.card_alt, pal.card_bot, pal.border, pal.text, 16);
    } else {
        font_draw_text(440, 220, "曲库为空，请放入音频并重扫", 16, pal.warn);
    }
}

static void render_video(AppContext *ctx, ThemePalette pal)
{
    draw_topbar(ctx, pal, "影院视频播放");
    PlayerStatus pst = player_get_status();

    draw_glass_card(110, 56, 580, 336, 14, pal, 1);
    gfx_fill_round_rect(118, 64, 564, 320, 10, 0x00050811);
    gfx_draw_round_rect(118, 64, 564, 320, 10, pal.accent);

    static uint32_t vid_frame_buf[VIDEO_STAGE_W * VIDEO_STAGE_H];
    int vw = 0, vh = 0;
    int has_frame = (pst.is_playing && pst.kind == MEDIA_VIDEO) &&
                    player_copy_video_frame(vid_frame_buf, &vw, &vh, &ctx->last_vid_seq);

    if (has_frame) {
        gfx_blit_rgb_rect(120, 66, vw, vh, vid_frame_buf);
        if (ctx->lib.video_count > 0 && ctx->cur_video_idx < ctx->lib.video_count) {
            gfx_fill_round_rect_alpha(126, 72, 260, 26, 6, 0x00090E1A, 175);
            font_draw_text_clipped(134, 77, 244, ctx->lib.videos[ctx->cur_video_idx].title, 16, 0x00F8FAFC);
        }
        if (pst.is_paused) {
            gfx_fill_round_rect_alpha(330, 198, 140, 44, 22, 0x00090E1A, 210);
            gfx_draw_round_rect(330, 198, 140, 44, 22, pal.accent_end);
            font_draw_text(376, 212, "已暂停", 16, 0x00FFFFFF);
        }
    } else if (ctx->lib.video_count > 0 && ctx->cur_video_idx < ctx->lib.video_count) {
        const VideoItem *v = &ctx->lib.videos[ctx->cur_video_idx];
        gfx_draw_radial_glow(400, 210, 140, pal.accent, 36);
        gfx_draw_icon(ICON_VIDEO, 400, 165, 34, pal.accent_end);
        int tw = font_measure_width(v->title, 24);
        font_draw_text(400 - tw / 2, 196, v->title, 24, 0x00F8FAFC);
        const char *st = pst.is_playing ? "正在缓冲视频帧（内嵌帧缓冲直绘，无外部弹窗）..."
                                        : "内置帧缓冲直接播放 · 点击【播放】在虚拟屏内观看";
        int sw = font_measure_width(st, 16);
        font_draw_text(400 - sw / 2, 236, st, 16, 0x0094A3B8);
    } else {
        font_draw_text(300, 200, "未找到视频文件", 24, pal.warn);
    }

    for (int i = 0; i < 3; i++) {
        char lbl[24];
        snprintf(lbl, sizeof(lbl), "视频%d", i + 1);
        int act = (ctx->cur_video_idx == i);
        draw_pill_btn(14 + i * 74, 404, 68, 52, 10, ICON_NONE, lbl,
                      act ? pal.accent : pal.card, act ? pal.accent_end : pal.card_bot,
                      act ? pal.accent : pal.border, act ? 0x00FFFFFF : pal.text, 16);
    }
    draw_pill_btn(242, 404, 102, 52, 26,
                  (pst.is_playing && !pst.is_paused) ? ICON_PAUSE : ICON_PLAY,
                  (pst.is_playing && !pst.is_paused) ? "暂停" : "播放",
                  pal.accent, pal.accent_end, pal.accent, 0x00FFFFFF, 16);
    draw_pill_btn(352, 404, 78, 52, 10, ICON_PREV, "上个", pal.card, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(438, 404, 78, 52, 10, ICON_NEXT, "下个", pal.card, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(524, 404, 68, 52, 10, ICON_NONE, "-3s", pal.card, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(600, 404, 68, 52, 10, ICON_NONE, "+3s", pal.card, pal.card_bot, pal.border, pal.text, 16);
    char sp[24];
    snprintf(sp, sizeof(sp), "%.1fx", pst.speed > 0.1f ? pst.speed : 1.0f);
    draw_pill_btn(676, 404, 110, 52, 10, ICON_NONE, sp,
                  pal.accent2, pal.accent2_end, pal.accent2, 0x00FFFFFF, 16);
}

static void render_ai_taste(AppContext *ctx, ThemePalette pal)
{
    draw_topbar(ctx, pal, "AI 听歌口味分析");
    UserStats st;
    rec_compute_stats(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &st);
    const UserProfile *u = userdata_active_const(&ctx->store);

    draw_glass_card(14, 54, 362, 412, 14, pal, 1);
    gfx_fill_round_rect(28, 54, 48, 3, 1, pal.accent);

    char stat_hdr[96];
    snprintf(stat_hdr, sizeof(stat_hdr), "%s · 真实听歌数据", u->display_name);
    font_draw_text(28, 66, stat_hdr, 16, pal.accent_end);

    /* 两个统计数字 KPI 小卡 */
    gfx_fill_round_rect_alpha(26, 92, 162, 46, 8, pal.card_alt, 200);
    gfx_fill_round_rect_alpha(198, 92, 164, 46, 8, pal.card_alt, 200);
    char k1[48], k2[48];
    snprintf(k1, sizeof(k1), "收听 %ds / %d次", st.total_real_sec, st.total_real_plays);
    snprintf(k2, sizeof(k2), "完播%d · 藏%d首", st.complete_plays, u->fav_count);
    font_draw_text_clipped(34, 107, 146, k1, 16, pal.text);
    font_draw_text_clipped(206, 107, 148, k2, 16, pal.ok);

    font_draw_text(28, 150, "类型时长分布:", 16, pal.accent2);
    for (int i = 0; i < 4; i++) {
        int gy = 174 + i * 26;
        if (i < st.genre_count) {
            font_draw_text_clipped(28, gy, 80, st.top_genres[i], 16, pal.text);
            draw_progress_track(114, gy + 3, 182, 12, st.top_genre_pct[i] * 10,
                                pal.pill_bg, pal.accent, pal.accent_end, 0);
            char pct[16];
            snprintf(pct, sizeof(pct), "%d%%", st.top_genre_pct[i]);
            font_draw_text(306, gy, pct, 16, pal.text_dim);
        } else if (i == 0 && st.genre_count == 0) {
            font_draw_text(28, gy, "暂无正式分布（请在下方点选初始风格）", 16, pal.text_muted);
        }
    }

    font_draw_text(28, 282, "常听曲目 Top 3:", 16, pal.accent2);
    for (int i = 0; i < 3; i++) {
        int ty = 306 + i * 24;
        if (i < st.top_track_count) {
            char tt[96];
            snprintf(tt, sizeof(tt), "%d. %s (%ds)",
                     i + 1, ctx->lib.tracks[st.top_track_idx[i]].title, st.top_track_sec[i]);
            font_draw_text_clipped(28, ty, 332, tt, 16, pal.text);
        } else if (i == 0 && st.top_track_count == 0) {
            font_draw_text(28, ty, "暂无常听曲目记录", 16, pal.text_muted);
        }
    }

    font_draw_text(28, 382, "冷启动偏好引导 (点击切换):", 16, pal.warn);
    const char *gs[4] = {"纯音乐", "Lo-Fi", "民谣", "电子"};
    for (int i = 0; i < 4; i++) {
        int on = 0;
        for (int k = 0; k < u->pref_genre_count; k++) {
            if (strcmp(u->pref_genres[k], gs[i]) == 0) on = 1;
        }
        draw_pill_btn(24 + i * 86, 408, 80, 40, 10, ICON_NONE, gs[i],
                      on ? pal.accent : pal.card_alt, on ? pal.accent_end : pal.card_bot,
                      on ? pal.accent : pal.border, on ? 0x00FFFFFF : pal.text, 16);
    }

    /* 右栏：AI 总结玻璃卡 */
    draw_glass_card(388, 54, 398, 412, 14, pal, 1);
    gfx_fill_round_rect(402, 54, 48, 3, 1, pal.ok);
    char src_hdr[192];
    snprintf(src_hdr, sizeof(src_hdr), "分析来源: %s", ctx->taste_source_label);
    font_draw_text_clipped(402, 66, 370, src_hdr, 16, pal.ok);

    gfx_fill_round_rect_alpha(400, 94, 374, 298, 10, pal.card_alt, 140);
    int tot_lines = 0;
    font_draw_wrapped(412, 104, 350, 278, 6, ctx->taste_ai_text, 16, pal.text,
                      ctx->taste_scroll, &tot_lines);

    draw_pill_btn(402, 406, 152, 44, 12, ICON_SPARKLE,
                  ai_client_is_loading() ? "请求中..." : "异步AI分析",
                  pal.accent, pal.accent_end, pal.accent, 0x00FFFFFF, 16);
    draw_pill_btn(564, 406, 100, 44, 12, ICON_NONE, "上翻",
                  pal.card_alt, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(674, 406, 100, 44, 12, ICON_NONE, "下翻",
                  pal.card_alt, pal.card_bot, pal.border, pal.text, 16);
}

static void render_ai_playlist(AppContext *ctx, ThemePalette pal)
{
    draw_topbar(ctx, pal, "自然语言生成歌单");

    draw_pill_btn(14, 50, 186, 34, 10, ICON_NONE, "半小时写作业少人声", pal.card, pal.card_bot, pal.accent, pal.text, 16);
    draw_pill_btn(206, 50, 174, 34, 10, ICON_NONE, "轻快活力运动歌单", pal.card, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(386, 50, 174, 34, 10, ICON_NONE, "深夜治愈舒缓放松", pal.card, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(566, 50, 220, 34, 10, ICON_SPARKLE,
                  ai_client_is_loading() ? "AI 生成中..." : "异步AI生成歌单",
                  pal.accent2, pal.accent2_end, pal.accent2, 0x00FFFFFF, 16);

    draw_pill_btn(14, 90, 140, 34, 10, ICON_NONE, "再轻快一点", pal.card_alt, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(160, 90, 170, 34, 10, ICON_NONE, "保留第1首重选", pal.card_alt, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(336, 90, 160, 34, 10, ICON_NONE, "换一些没听过的", pal.card_alt, pal.card_bot, pal.border, pal.text, 16);

    gfx_fill_round_rect_alpha(504, 90, 282, 34, 10, pal.card, 220);
    gfx_draw_round_rect(504, 90, 282, 34, 10, pal.border_hi);
    font_draw_text_clipped(514, 99, 262, ctx->nl_query, 16, pal.accent_end);

    /* 左：歌单结果卡片 */
    draw_glass_card(14, 132, 448, 336, 14, pal, 1);
    char hdr[96];
    snprintf(hdr, sizeof(hdr), "结果 (%s · 共%d首 · %ds)",
             ctx->nl_playlist.source_label, ctx->nl_playlist.count, ctx->nl_playlist.total_duration_sec);
    font_draw_text_clipped(26, 142, 424, hdr, 16, pal.accent_end);

    int max_show = ctx->nl_playlist.count < 6 ? ctx->nl_playlist.count : 6;
    for (int i = 0; i < max_show; i++) {
        int idx = library_find_track_by_id(&ctx->lib, ctx->nl_playlist.track_ids[i]);
        if (idx < 0) continue;
        const Track *t = &ctx->lib.tracks[idx];
        int ry = 168 + i * 40;
        gfx_fill_round_rect_alpha(22, ry, 432, 36, 8, pal.card_alt, 200);
        gfx_fill_round_rect(22, ry + 8, 3, 20, 1, pal.accent);
        char line[128];
        snprintf(line, sizeof(line), "%d.[%s] %s (%ds) - %s",
                 i + 1, t->id, t->title, t->duration_sec, ctx->nl_playlist.reasons[i]);
        font_draw_text_clipped(32, ry + 9, 412, line, 16, pal.text);
    }

    draw_pill_btn(24, 416, 200, 42, 12, ICON_PLAY, "一键播放整张歌单",
                  pal.accent, pal.accent_end, pal.accent, 0x00FFFFFF, 16);
    font_draw_text(234, 428, "可点单曲或终端输中文", 16, pal.text_dim);

    /* 右：条件核验卡 */
    draw_glass_card(472, 132, 314, 336, 14, pal, 1);
    font_draw_text(486, 142, "条件核验与生成说明:", 16, pal.ok);
    font_draw_wrapped(486, 168, 286, 116, 4, ctx->nl_playlist.summary, 16, pal.text, 0, NULL);
    gfx_fill_rect(486, 286, 286, 1, pal.border);
    if (ctx->nl_playlist.warning[0]) {
        font_draw_text(486, 296, "约束差距提示:", 16, pal.warn);
        font_draw_wrapped(486, 320, 286, 136, 4, ctx->nl_playlist.warning, 16, pal.warn, 0, NULL);
    } else {
        font_draw_text(486, 296, "AI DJ 导语:", 16, pal.accent2);
        font_draw_wrapped(486, 320, 286, 136, 4, ctx->nl_playlist.dj_intro, 16, pal.text_dim, 0, NULL);
    }
}

static void render_radio(AppContext *ctx, ThemePalette pal)
{
    draw_topbar(ctx, pal, "反馈驱动私人电台");

    draw_pill_btn(14, 52, 118, 40, 10, ICON_NONE, "熟悉模式",
                  ctx->radio.mode == RADIO_FAMILIAR ? pal.accent : pal.card,
                  ctx->radio.mode == RADIO_FAMILIAR ? pal.accent_end : pal.card_bot,
                  pal.border, ctx->radio.mode == RADIO_FAMILIAR ? 0x00FFFFFF : pal.text, 16);
    draw_pill_btn(140, 52, 118, 40, 10, ICON_NONE, "探索模式",
                  ctx->radio.mode == RADIO_EXPLORE ? pal.accent : pal.card,
                  ctx->radio.mode == RADIO_EXPLORE ? pal.accent_end : pal.card_bot,
                  pal.border, ctx->radio.mode == RADIO_EXPLORE ? 0x00FFFFFF : pal.text, 16);

    const char *stags[3] = {"学习", "夜景", "运动"};
    const char *slbls[3] = {"场景:学习", "场景:夜景", "场景:运动"};
    for (int i = 0; i < 3; i++) {
        int on = (ctx->radio.mode == RADIO_SCENE && strcmp(ctx->radio.scene_tag, stags[i]) == 0);
        draw_pill_btn(266 + i * 132, 52, 124, 40, 10, ICON_NONE, slbls[i],
                      on ? pal.accent : pal.card, on ? pal.accent_end : pal.card_bot,
                      pal.border, on ? 0x00FFFFFF : pal.text, 16);
    }
    draw_pill_btn(662, 52, 124, 40, 10, ICON_SPARKLE, "AI重排",
                  pal.accent2, pal.accent2_end, pal.accent2, 0x00FFFFFF, 16);

    /* 左上：正在播放电台卡 + 专辑封面 */
    draw_glass_card(14, 102, 446, 232, 14, pal, 1);
    int tidx = (ctx->radio.queue_count > 0) ? ctx->radio.queue_indices[ctx->radio.queue_pos] : ctx->cur_track_idx;
    if (tidx >= 0 && tidx < ctx->lib.track_count) {
        const Track *t = &ctx->lib.tracks[tidx];
        gfx_draw_album_art(28, 114, 62, 62, 10, tidx, t->genre);
        font_draw_text_clipped(102, 114, 344, t->title, 24, pal.text);
        char info[96];
        snprintf(info, sizeof(info), "%s · %s · %s · %s", t->artist, t->genre, t->mood, t->scene);
        font_draw_text_clipped(102, 146, 344, info, 16, pal.accent_end);
    }
    font_draw_text(28, 186, ctx->radio_show_reason ? "推荐理由详情:" : "实时调度说明:", 16, pal.accent2);
    font_draw_wrapped(28, 210, 418, 64, 4, ctx->radio.current_reason, 16, pal.text_dim, 0, NULL);

    PlayerStatus pst = player_get_status();
    draw_pill_btn(28, 282, 130, 42, 21,
                  (pst.is_playing && !pst.is_paused) ? ICON_PAUSE : ICON_PLAY,
                  (pst.is_playing && !pst.is_paused) ? "暂停" : "播放电台",
                  pal.accent, pal.accent_end, pal.accent, 0x00FFFFFF, 16);
    draw_pill_btn(170, 282, 130, 42, 12, ICON_NEXT, "下一首",
                  pal.card_alt, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(312, 282, 134, 42, 12, ICON_NONE, "为什么推荐?",
                  pal.card_alt, pal.card_bot, pal.accent2, pal.text, 16);

    /* 左下：高定暗夜玻璃反馈卡 (替代刺眼大色块) */
    draw_bento_card(14, 348, 140, 114, ICON_HEART, pal.ok, "喜欢", "强化同类偏好", pal);
    draw_bento_card(166, 348, 140, 114, ICON_MINUS, pal.warn, "减少这类", "降权并跳过", pal);
    draw_bento_card(318, 348, 142, 114, ICON_RADIO, pal.danger, "换种风格", "立刻切流派", pal);

    /* 右：后续候选队列 */
    draw_glass_card(472, 102, 314, 360, 14, pal, 1);
    char qhdr[64];
    snprintf(qhdr, sizeof(qhdr), "后续候选队列 (反馈#%d)", ctx->radio.feedback_seq);
    font_draw_text(486, 112, qhdr, 16, pal.accent_end);

    for (int i = 0; i < 6 && i < ctx->radio.queue_count; i++) {
        int qpos = (ctx->radio.queue_pos + i) % ctx->radio.queue_count;
        int qi = ctx->radio.queue_indices[qpos];
        const Track *qt = &ctx->lib.tracks[qi];
        int ry = 142 + i * 52;
        if (i == 0) {
            gfx_fill_round_rect_grad(484, ry, 290, 46, 8, pal.accent, pal.accent_end, 1);
            gfx_draw_icon(ICON_PLAY, 498, ry + 13, 12, 0x00FFFFFF);
        } else {
            gfx_fill_round_rect_alpha(484, ry, 290, 46, 8, pal.card_alt, 200);
        }
        char l1[80];
        snprintf(l1, sizeof(l1), "%s [%s]", qt->title, qt->genre);
        font_draw_text_clipped(i == 0 ? 510 : 494, ry + 5, 258, l1, 16, i == 0 ? 0x00FFFFFF : pal.text);
        font_draw_text_clipped(494, ry + 25, 274, ctx->radio.queue_reasons[qpos], 16,
                               i == 0 ? 0x00E0F2FE : pal.text_dim);
    }
}

static void render_dual_user(AppContext *ctx, ThemePalette pal)
{
    draw_topbar(ctx, pal, "双人共同歌单");

    draw_pill_btn(14, 52, 142, 34, 10, ICON_NONE, "A设:静心学习", pal.card, pal.card_bot, pal.accent, pal.text, 16);
    draw_pill_btn(162, 52, 142, 34, 10, ICON_NONE, "A设:民谣流行", pal.card, pal.card_bot, pal.accent, pal.text, 16);
    draw_pill_btn(318, 52, 142, 34, 10, ICON_NONE, "B设:动感电子", pal.card, pal.card_bot, pal.accent2, pal.text, 16);
    draw_pill_btn(466, 52, 142, 34, 10, ICON_NONE, "B设:民谣流行", pal.card, pal.card_bot, pal.accent2, pal.text, 16);
    draw_pill_btn(622, 52, 164, 34, 10, ICON_PLAY, "播放共同歌单", pal.accent, pal.accent_end, pal.accent, 0x00FFFFFF, 16);

    draw_pill_btn(14, 92, 180, 36, 10, ICON_NONE, "更照顾用户A",
                  ctx->dual_bias == DUAL_BIAS_A ? pal.accent : pal.card_alt,
                  ctx->dual_bias == DUAL_BIAS_A ? pal.accent_end : pal.card_bot,
                  pal.border, ctx->dual_bias == DUAL_BIAS_A ? 0x00FFFFFF : pal.text, 16);
    draw_pill_btn(202, 92, 180, 36, 10, ICON_NONE, "双方平衡 (50:50)",
                  ctx->dual_bias == DUAL_BALANCED ? pal.accent : pal.card_alt,
                  ctx->dual_bias == DUAL_BALANCED ? pal.accent_end : pal.card_bot,
                  pal.border, ctx->dual_bias == DUAL_BALANCED ? 0x00FFFFFF : pal.text, 16);
    draw_pill_btn(390, 92, 180, 36, 10, ICON_NONE, "更照顾用户B",
                  ctx->dual_bias == DUAL_BIAS_B ? pal.accent : pal.card_alt,
                  ctx->dual_bias == DUAL_BIAS_B ? pal.accent_end : pal.card_bot,
                  pal.border, ctx->dual_bias == DUAL_BIAS_B ? 0x00FFFFFF : pal.text, 16);
    draw_pill_btn(578, 92, 208, 36, 10, ICON_SPARKLE, "异步AI协调生成",
                  pal.accent2, pal.accent2_end, pal.accent2, 0x00FFFFFF, 16);

    gfx_fill_round_rect_alpha(14, 134, 772, 34, 8, pal.card, 210);
    gfx_draw_round_rect(14, 134, 772, 34, 8, pal.border);
    font_draw_text_clipped(24, 143, 752, ctx->dual_summary, 16, pal.ok);

    draw_glass_card(14, 174, 772, 294, 14, pal, 1);
    int show = ctx->dual_playlist.count < 7 ? ctx->dual_playlist.count : 7;
    for (int i = 0; i < show; i++) {
        int idx = library_find_track_by_id(&ctx->lib, ctx->dual_playlist.track_ids[i]);
        if (idx < 0) continue;
        const Track *t = &ctx->lib.tracks[idx];
        int ry = 184 + i * 39;
        gfx_fill_round_rect_alpha(24, ry, 752, 34, 8, pal.card_alt, 200);
        gfx_fill_round_rect(24, ry + 7, 3, 20, 1, pal.accent2);
        char row[180];
        snprintf(row, sizeof(row), "%d. 《%s》 (%s·%ds)  —  %s",
                 i + 1, t->title, t->genre, t->duration_sec, ctx->dual_playlist.reasons[i]);
        font_draw_text_clipped(36, ry + 9, 730, row, 16, pal.text);
    }
}

static void render_music_photo(AppContext *ctx, ThemePalette pal)
{
    draw_topbar(ctx, pal, "音乐相册主题联动");

    draw_glass_card(14, 52, 430, 278, 14, pal, 1);
    if (ctx->lib.photo_count > 0) {
        const PhotoItem *ph = &ctx->lib.photos[ctx->mp_photo_idx];
        gfx_draw_bmp_rect(ph->file_path, 22, 60, 414, 248);
        gfx_fill_round_rect_alpha(22, 274, 414, 34, 0, 0x00090E1A, 185);
        font_draw_text_clipped(30, 282, 398, ph->title, 16, 0x00F8FAFC);
    }

    font_draw_text(458, 54, "1. 选择相册主题 (用户手动指定):", 16, pal.accent_end);
    for (int i = 0; i < PHOTO_THEME_CNT; i++) {
        int bx = 458 + (i % 3) * 110;
        int by = 80 + (i / 3) * 42;
        int on = (ctx->mp_theme_idx == i);
        draw_pill_btn(bx, by, 104, 36, 10, ICON_NONE, PHOTO_THEMES[i],
                      on ? pal.accent : pal.card, on ? pal.accent_end : pal.card_bot,
                      on ? pal.accent : pal.border, on ? 0x00FFFFFF : pal.text, 16);
    }

    font_draw_text(458, 170, "2. 配乐自然语言微调:", 16, pal.accent2);
    draw_pill_btn(458, 194, 80, 36, 10, ICON_NONE, "默认",
                  !ctx->mp_nl_tweak[0] ? pal.accent2 : pal.card,
                  !ctx->mp_nl_tweak[0] ? pal.accent2_end : pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(544, 194, 80, 36, 10, ICON_NONE, "更轻快",
                  strcmp(ctx->mp_nl_tweak, "轻快") == 0 ? pal.accent2 : pal.card,
                  strcmp(ctx->mp_nl_tweak, "轻快") == 0 ? pal.accent2_end : pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(630, 194, 74, 36, 10, ICON_NONE, "更舒缓",
                  strcmp(ctx->mp_nl_tweak, "舒缓") == 0 ? pal.accent2 : pal.card,
                  strcmp(ctx->mp_nl_tweak, "舒缓") == 0 ? pal.accent2_end : pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(710, 194, 76, 36, 10, ICON_NONE, "纯音乐",
                  strcmp(ctx->mp_nl_tweak, "纯音乐") == 0 ? pal.accent2 : pal.card,
                  strcmp(ctx->mp_nl_tweak, "纯音乐") == 0 ? pal.accent2_end : pal.card_bot, pal.border, pal.text, 16);

    draw_pill_btn(458, 244, 160, 42, 12, ctx->mp_playing ? ICON_PAUSE : ICON_PLAY,
                  ctx->mp_playing ? "停止联动" : "开始联动轮播",
                  ctx->mp_playing ? pal.danger : pal.ok,
                  ctx->mp_playing ? 0x00BE123C : 0x00059669,
                  pal.border, 0x00FFFFFF, 16);
    draw_pill_btn(626, 244, 160, 42, 12, ICON_NEXT, "切歌",
                  pal.card, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(458, 294, 104, 38, 10, ICON_PREV, "上一图", pal.card, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(570, 294, 104, 38, 10, ICON_NEXT, "下一图", pal.card, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(682, 294, 104, 38, 10, ICON_PAUSE, "暂停/续", pal.card, pal.card_bot, pal.border, pal.text, 16);

    draw_glass_card(14, 340, 772, 128, 12, pal, 1);
    font_draw_text_clipped(26, 348, 748, ctx->mp_playlist.summary, 16, pal.warn);
    for (int i = 0; i < 3 && i < ctx->mp_playlist.count; i++) {
        int idx = library_find_track_by_id(&ctx->lib, ctx->mp_playlist.track_ids[i]);
        if (idx < 0) continue;
        char row[140];
        snprintf(row, sizeof(row), "%d. 《%s》 (%s) — %s",
                 i + 1, ctx->lib.tracks[idx].title, ctx->lib.tracks[idx].genre, ctx->mp_playlist.reasons[i]);
        font_draw_text_clipped(26, 376 + i * 28, 748, row, 16, pal.text);
    }
}

static void render_report(AppContext *ctx, ThemePalette pal)
{
    draw_topbar(ctx, pal, "听歌报告与 AI DJ");

    draw_pill_btn(14, 52, 124, 38, 10, ICON_NONE, "今日统计",
                  !ctx->report_weekly ? pal.accent : pal.card,
                  !ctx->report_weekly ? pal.accent_end : pal.card_bot,
                  pal.border, !ctx->report_weekly ? 0x00FFFFFF : pal.text, 16);
    draw_pill_btn(146, 52, 124, 38, 10, ICON_NONE, "本周统计",
                  ctx->report_weekly ? pal.accent : pal.card,
                  ctx->report_weekly ? pal.accent_end : pal.card_bot,
                  pal.border, ctx->report_weekly ? 0x00FFFFFF : pal.text, 16);
    draw_pill_btn(282, 52, 160, 38, 10, ICON_SPARKLE, "异步AI报告总结",
                  pal.accent2, pal.accent2_end, pal.accent2, 0x00FFFFFF, 16);
    draw_pill_btn(452, 52, 168, 38, 10, ICON_PHOTO, "导出报告图(BMP)",
                  pal.ok, 0x00059669, pal.ok, 0x00FFFFFF, 16);
    draw_pill_btn(630, 52, 156, 38, 10, ICON_RADIO, "刷新AI DJ导语",
                  pal.card, pal.card_bot, pal.border, pal.text, 16);

    UserStats st;
    rec_compute_stats(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &st);
    const UserProfile *u = userdata_active_const(&ctx->store);

    draw_glass_card(14, 100, 376, 366, 14, pal, 1);
    font_draw_text(28, 112, ctx->report_weekly ? "本周真实听歌数据" : "今日真实听歌数据", 16, pal.accent_end);

    int s_sec = ctx->report_weekly ? st.week_sec : st.today_sec;
    int s_cnt = ctx->report_weekly ? st.week_plays : st.today_plays;
    char l1[96], l2[96];
    snprintf(l1, sizeof(l1), "用户: %s | 时长: %d分%d秒 (%d次)", u->display_name, s_sec / 60, s_sec % 60, s_cnt);
    snprintf(l2, sizeof(l2), "总完播: %d次 | 当前收藏: %d首", st.complete_plays, u->fav_count);
    font_draw_text(28, 140, l1, 16, pal.text);
    font_draw_text(28, 166, l2, 16, pal.text_dim);

    font_draw_text(28, 200, "类型偏好分布:", 16, pal.accent2);
    for (int i = 0; i < 4; i++) {
        int gy = 226 + i * 28;
        if (i < st.genre_count) {
            font_draw_text_clipped(28, gy, 84, st.top_genres[i], 16, pal.text);
            draw_progress_track(118, gy + 4, 190, 12, st.top_genre_pct[i] * 10,
                                pal.pill_bg, pal.accent2, pal.accent_end, 0);
            char pstr[16];
            snprintf(pstr, sizeof(pstr), "%d%%", st.top_genre_pct[i]);
            font_draw_text(318, gy, pstr, 16, pal.text_dim);
        }
    }
    if (ctx->export_msg[0]) {
        font_draw_wrapped(28, 360, 348, 96, 4, ctx->export_msg, 16, pal.ok, 0, NULL);
    }

    draw_glass_card(402, 100, 384, 366, 14, pal, 1);
    font_draw_text(416, 112, "听歌报告总结:", 16, pal.accent_end);
    font_draw_wrapped(416, 138, 356, 146, 4, ctx->report_ai_text, 16, pal.text, 0, NULL);

    gfx_fill_round_rect_alpha(414, 294, 360, 158, 10, pal.card_alt, 200);
    gfx_draw_round_rect(414, 294, 360, 158, 10, pal.border);
    char dj_hdr[96];
    snprintf(dj_hdr, sizeof(dj_hdr), "AI DJ 导语 (%s):", ctx->report_dj_src);
    font_draw_text_clipped(426, 304, 336, dj_hdr, 16, pal.warn);
    font_draw_wrapped(426, 330, 336, 114, 4, ctx->report_dj_text, 16, pal.text, 0, NULL);
}

static void render_team(AppContext *ctx, ThemePalette pal)
{
    draw_topbar(ctx, pal, "团队介绍与分工");
    draw_glass_card(20, 58, 760, 404, 14, pal, 1);
    gfx_fill_round_rect(40, 58, 64, 3, 1, pal.accent);

    font_draw_text(40, 74, "项目名称：基于 Linux 的 AI 个性化多媒体终端", 24, pal.accent_end);
    font_draw_text(40, 112, "技术架构：Ubuntu 虚拟屏 (/dev/ubuntu_lcd + /dev/ubuntu_event) · Linux C99 · MPlayer Slave", 16, pal.text);
    font_draw_text(40, 140, "AI 适配：多厂商可配置 HTTP/JSON 异步桥接 + 本地规则引擎 + 真实PCM频谱分析", 16, pal.text_dim);

    const char *rows[4] = {
        "角色        姓名            学号              主要分工",
        "组长     【待填写】       【待填写】       总体架构、AI个性化模块与联调",
        "组员1    【待填写】       【待填写】       LCD图形字库、触摸输入与相册视频",
        "组员2    【待填写】       【待填写】       音频播放、统计日志、测试与报告"
    };
    for (int i = 0; i < 4; i++) {
        int ry = 186 + i * 52;
        if (i == 0) {
            gfx_fill_round_rect_grad(40, ry, 720, 42, 8, pal.accent, pal.accent_end, 1);
        } else {
            gfx_fill_round_rect_alpha(40, ry, 720, 42, 8, pal.card_alt, 200);
        }
        font_draw_text(56, ry + 12, rows[i], 16, i == 0 ? 0x00FFFFFF : pal.text);
    }
    font_draw_text(40, 416, "注：未知成员姓名与学号已按要求保留【待填写】占位，报告撰写前再核实补全。", 16, pal.warn);
}

static void render_settings(AppContext *ctx, ThemePalette pal)
{
    draw_topbar(ctx, pal, "系统与 AI 设置");
    UserProfile *u = userdata_active(&ctx->store);

    draw_pill_btn(20, 64, 240, 56, 12, ICON_USERS,
                  strcmp(u->id, "user_a") == 0 ? "当前: 用户A (点击切B)" : "当前: 用户B (点击切A)",
                  pal.accent, pal.accent_end, pal.accent, 0x00FFFFFF, 16);
    draw_pill_btn(280, 64, 240, 56, 12, ICON_THEME,
                  u->theme == THEME_DARK ? "界面配色: 深色极客" : "界面配色: 浅色清新",
                  pal.card, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(540, 64, 240, 56, 12, ICON_NONE,
                  u->is_test_mode ? "测试模式: 开启(不计偏好)" : "测试模式: 关闭(正式统计)",
                  u->is_test_mode ? pal.warn : pal.ok,
                  u->is_test_mode ? 0x00B45309 : 0x00059669,
                  pal.border, 0x00FFFFFF, 16);

    draw_pill_btn(20, 140, 240, 56, 12, ICON_MUSIC, "重新扫描本地曲库/视频",
                  pal.card, pal.card_bot, pal.border, pal.text, 16);
    draw_pill_btn(280, 140, 240, 56, 12, ICON_NONE, "清空当前用户记录与偏好",
                  pal.danger, 0x00BE123C, pal.danger, 0x00FFFFFF, 16);
    draw_pill_btn(540, 140, 240, 56, 12, ICON_NONE, "退出终端程序",
                  pal.card, pal.card_bot, pal.danger, pal.danger, 16);

    draw_glass_card(20, 218, 760, 238, 14, pal, 1);

    char cfg[256];
    ai_client_get_config_summary(cfg, sizeof(cfg));
    font_draw_text(36, 234, "AI 模型服务配置状态 (凭据绝不写入源码/日志):", 16, pal.accent_end);
    font_draw_wrapped(36, 264, 728, 54, 4, cfg, 16, pal.text, 0, NULL);

    char info[256];
    snprintf(info, sizeof(info),
             "硬件接口状态: LCD=%s | Touch=%s | 曲库=%d首 | 视频=%d个 | 相册=%d张\n"
             "外部输入方式: 支持在终端或管道 /tmp/ai_term_cmd.fifo 直接输入中文自然语言句。",
             gfx_is_hw_connected() ? "已连接/dev/ubuntu_lcd" : "离屏模式",
             "已就绪", ctx->lib.track_count, ctx->lib.video_count, ctx->lib.photo_count);
    font_draw_wrapped(36, 330, 728, 100, 6, info, 16, pal.text_dim, 0, NULL);
}

void ui_render(AppContext *ctx)
{
    ThemeMode tm = userdata_active_const(&ctx->store)->theme;
    ThemePalette pal = gfx_get_palette(tm);
    draw_backdrop(pal, tm);

    switch (ctx->page) {
        case PAGE_HOME: render_home(ctx, pal); break;
        case PAGE_PHOTO: render_photo(ctx, pal); break;
        case PAGE_MUSIC: render_music(ctx, pal); break;
        case PAGE_VIDEO: render_video(ctx, pal); break;
        case PAGE_AI_TASTE: render_ai_taste(ctx, pal); break;
        case PAGE_AI_PLAYLIST: render_ai_playlist(ctx, pal); break;
        case PAGE_RADIO: render_radio(ctx, pal); break;
        case PAGE_DUAL_USER: render_dual_user(ctx, pal); break;
        case PAGE_MUSIC_PHOTO: render_music_photo(ctx, pal); break;
        case PAGE_REPORT: render_report(ctx, pal); break;
        case PAGE_TEAM: render_team(ctx, pal); break;
        case PAGE_SETTINGS: render_settings(ctx, pal); break;
        default: render_home(ctx, pal); break;
    }

    if (ctx->toast_ttl > 0.0 && ctx->toast[0]) {
        gfx_draw_soft_shadow(180, 434, 440, 34, 17, 4, 90);
        gfx_fill_round_rect_alpha(180, 434, 440, 34, 17, 0x000F172A, 235);
        gfx_draw_round_rect(180, 434, 440, 34, 17, pal.accent_end);
        int tw = font_measure_width(ctx->toast, 16);
        font_draw_text_clipped(400 - tw / 2, 443, 420, ctx->toast, 16, 0x00FFFFFF);
    }

    gfx_flush();
    ctx->dirty = 0;
}

static void toggle_active_user(AppContext *ctx)
{
    ListenEvent ev;
    player_stop(END_STOP_EXIT, &ev);
    record_listen_event(ctx, &ev);

    ctx->store.active_user_idx = (ctx->store.active_user_idx == 0) ? 1 : 0;
    UserProfile *u = userdata_active(&ctx->store);
    userdata_load_events_for_user(&ctx->store, u->id);
    sync_player_context(ctx);
    refresh_local_taste(ctx);
    refresh_report_view(ctx);
    rec_radio_build_queue(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &ctx->radio);

    char msg[128];
    snprintf(msg, sizeof(msg), "已切换至 %s（数据完全隔离）", u->display_name);
    set_toast(ctx, msg);
}

static void trigger_ai_async(AppContext *ctx, const char *task, const char *query, const char *extra)
{
    UserStats st;
    rec_compute_stats(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &st);
    snprintf(ctx->pending_ai_task, sizeof(ctx->pending_ai_task), "%s", task);
    ai_client_request(task, &ctx->lib, &ctx->store, ctx->store.active_user_idx, &st, query, extra);
    set_toast(ctx, "已发起异步AI请求（可正常播放与操作）");
}

void ui_handle_touch(AppContext *ctx, int x, int y)
{
    /* 1. 顶部栏公共交互 */
    if (y < 44) {
        if (hit(x, y, 8, 7, 82, 30)) {
            if (ctx->page == PAGE_HOME) {
                UserProfile *u = userdata_active(&ctx->store);
                u->theme = (u->theme == THEME_DARK) ? THEME_LIGHT : THEME_DARK;
                userdata_save_profile(&ctx->store, ctx->store.active_user_idx);
                set_toast(ctx, u->theme == THEME_DARK ? "已切换深色主题" : "已切换浅色主题");
            } else {
                switch_page(ctx, PAGE_HOME);
            }
            return;
        }
        if (hit(x, y, 310, 7, 200, 30)) {
            switch_page(ctx, PAGE_MUSIC);
            return;
        }
        if (hit(x, y, 518, 7, 86, 30)) {
            toggle_active_user(ctx);
            return;
        }
        if (hit(x, y, 610, 7, 82, 30)) {
            UserProfile *u = userdata_active(&ctx->store);
            u->is_test_mode = !u->is_test_mode;
            userdata_save_profile(&ctx->store, ctx->store.active_user_idx);
            sync_player_context(ctx);
            set_toast(ctx, u->is_test_mode ? "已开启测试模式（不计个人偏好）" : "已切回正式听歌记录");
            return;
        }
        return;
    }

    UserProfile *u = userdata_active(&ctx->store);
    PlayerStatus pst = player_get_status();

    switch (ctx->page) {
        case PAGE_HOME:
            if (hit(x, y, 14, 56, 260, 190)) switch_page(ctx, PAGE_MUSIC);
            else if (hit(x, y, 14, 256, 124, 140)) switch_page(ctx, PAGE_PHOTO);
            else if (hit(x, y, 150, 256, 124, 140)) switch_page(ctx, PAGE_VIDEO);
            else if (hit(x, y, 14, 408, 124, 56)) switch_page(ctx, PAGE_TEAM);
            else if (hit(x, y, 150, 408, 124, 56)) switch_page(ctx, PAGE_SETTINGS);
            else if (hit(x, y, 288, 88, 242, 118)) { refresh_local_taste(ctx); switch_page(ctx, PAGE_AI_TASTE); }
            else if (hit(x, y, 544, 88, 242, 118)) switch_page(ctx, PAGE_AI_PLAYLIST);
            else if (hit(x, y, 288, 218, 242, 118)) switch_page(ctx, PAGE_RADIO);
            else if (hit(x, y, 544, 218, 242, 118)) switch_page(ctx, PAGE_DUAL_USER);
            else if (hit(x, y, 288, 348, 242, 116)) switch_page(ctx, PAGE_MUSIC_PHOTO);
            else if (hit(x, y, 544, 348, 242, 116)) { refresh_report_view(ctx); switch_page(ctx, PAGE_REPORT); }
            break;

        case PAGE_PHOTO:
            if (hit(x, y, 608, 56, 176, 48) && ctx->lib.photo_count > 0) {
                ctx->photo_idx = (ctx->photo_idx - 1 + ctx->lib.photo_count) % ctx->lib.photo_count;
                ctx->photo_timer_acc = 0;
                ctx->dirty = 1;
            } else if (hit(x, y, 608, 114, 176, 48) && ctx->lib.photo_count > 0) {
                ctx->photo_idx = (ctx->photo_idx + 1) % ctx->lib.photo_count;
                ctx->photo_timer_acc = 0;
                ctx->dirty = 1;
            } else if (hit(x, y, 608, 180, 176, 48)) {
                ctx->photo_auto = !ctx->photo_auto;
                ctx->photo_timer_acc = 0;
                set_toast(ctx, ctx->photo_auto ? "已开启自动轮播" : "已关闭自动轮播");
            } else if (hit(x, y, 608, 238, 176, 48)) {
                u->slide_interval_sec = (u->slide_interval_sec == 2) ? 4 : (u->slide_interval_sec == 4 ? 6 : 2);
                userdata_save_profile(&ctx->store, ctx->store.active_user_idx);
                ctx->dirty = 1;
            } else if (hit(x, y, 608, 304, 176, 48)) {
                switch_page(ctx, PAGE_MUSIC_PHOTO);
            } else if (hit(x, y, 608, 414, 176, 52)) {
                switch_page(ctx, PAGE_HOME);
            }
            break;

        case PAGE_MUSIC: {
            for (int i = 0; i < 4; i++) {
                if (hit(x, y, 14 + i * 76, 52, 72, 28)) {
                    ctx->music_tab = i;
                    ctx->music_page_idx = 0;
                    ctx->dirty = 1;
                    return;
                }
            }
            if (hit(x, y, 14, 86, 148, 30)) {
                ctx->music_genre_idx = (ctx->music_genre_idx + 1) % GENRE_FILTER_CNT;
                ctx->music_page_idx = 0;
                ctx->dirty = 1;
                return;
            }
            if (hit(x, y, 168, 86, 146, 30)) {
                if (ctx->music_search[0]) ctx->music_search[0] = '\0';
                else library_scan(&ctx->lib, ctx->base_dir);
                set_toast(ctx, "曲库扫描已更新");
                return;
            }
            int list_idx[MAX_TRACKS];
            int list_cnt = build_music_list_indices(ctx, list_idx, MAX_TRACKS);
            int per_page = 8;
            int max_page = list_cnt > 0 ? (list_cnt - 1) / per_page : 0;
            int start = ctx->music_page_idx * per_page;

            for (int r = 0; r < per_page; r++) {
                if (hit(x, y, 14, 122 + r * 37, 300, 33) && start + r < list_cnt) {
                    ctx->active_queue_len = list_cnt < MAX_PLAYLIST_ITEMS ? list_cnt : MAX_PLAYLIST_ITEMS;
                    for (int k = 0; k < ctx->active_queue_len; k++) ctx->active_queue[k] = list_idx[k];
                    ctx->active_queue_pos = start + r;
                    play_track_idx(ctx, list_idx[start + r], 0);
                    return;
                }
            }
            if (hit(x, y, 14, 426, 94, 34) && ctx->music_page_idx > 0) {
                ctx->music_page_idx--; ctx->dirty = 1; return;
            }
            if (hit(x, y, 220, 426, 94, 34) && ctx->music_page_idx < max_page) {
                ctx->music_page_idx++; ctx->dirty = 1; return;
            }
            if (ctx->lib.track_count > 0 && ctx->cur_track_idx < ctx->lib.track_count) {
                const Track *ct = &ctx->lib.tracks[ctx->cur_track_idx];
                if (hit(x, y, 344, 138, 92, 28)) {
                    userdata_toggle_fav(&ctx->store, ctx->store.active_user_idx, ct->id);
                    set_toast(ctx, userdata_is_fav(u, ct->id) ? "已加入收藏" : "已取消收藏");
                    return;
                }
                if (hit(x, y, 444, 138, 104, 28)) {
                    userdata_add_to_custom_playlist(&ctx->store, ctx->store.active_user_idx, "我的自建歌单", ct->id);
                    set_toast(ctx, "已添加到【我的自建歌单】");
                    return;
                }
                if (hit(x, y, 556, 138, 110, 28)) {
                    ctx->sleep_timer_sec = (ctx->sleep_timer_sec == 0) ? 60 :
                                           (ctx->sleep_timer_sec == 60 ? 900 : 0);
                    ctx->sleep_elapsed_sec = 0;
                    ctx->dirty = 1;
                    return;
                }
                if (hit(x, y, 674, 138, 98, 28)) {
                    int li = library_find_track_by_id(&ctx->lib, u->last_track_id);
                    if (li >= 0) play_track_idx(ctx, li, u->last_pos_sec);
                    else set_toast(ctx, "暂无断点记录");
                    return;
                }
                if (hit(x, y, 470, 294, 300, 26) && pst.is_playing && ct->duration_sec > 0) {
                    int target = ((x - 470) * ct->duration_sec) / 300;
                    player_seek_abs(target);
                    ctx->dirty = 1;
                    return;
                }
                if (hit(x, y, 344, 326, 98, 46)) { play_next_in_context(ctx, -1); return; }
                if (hit(x, y, 450, 326, 114, 46)) {
                    if (pst.is_playing && pst.kind == MEDIA_AUDIO) {
                        player_toggle_pause();
                        ctx->dirty = 1;
                    } else {
                        play_track_idx(ctx, ctx->cur_track_idx, 0);
                    }
                    return;
                }
                if (hit(x, y, 572, 326, 98, 46)) { play_next_in_context(ctx, 1); return; }
                if (hit(x, y, 678, 326, 94, 46)) {
                    u->play_mode = (PlayMode)((u->play_mode + 1) % 3);
                    userdata_save_profile(&ctx->store, ctx->store.active_user_idx);
                    ctx->dirty = 1;
                    return;
                }
                if (hit(x, y, 344, 386, 82, 42)) {
                    u->volume = (u->volume >= 10) ? u->volume - 10 : 0;
                    player_set_volume(u->volume);
                    userdata_save_profile(&ctx->store, ctx->store.active_user_idx);
                    ctx->dirty = 1;
                    return;
                }
                if (hit(x, y, 430, 384, 252, 46)) {
                    int rel = x - 436;
                    if (rel < 0) rel = 0;
                    if (rel > 240) rel = 240;
                    int new_vol = (rel * 100 + 120) / 240;
                    if (new_vol < 0) new_vol = 0;
                    if (new_vol > 100) new_vol = 100;
                    if (new_vol != u->volume) {
                        u->volume = new_vol;
                        player_set_volume(u->volume);
                        userdata_save_profile(&ctx->store, ctx->store.active_user_idx);
                        ctx->dirty = 1;
                    }
                    return;
                }
                if (hit(x, y, 686, 386, 86, 42)) {
                    u->volume = (u->volume <= 90) ? u->volume + 10 : 100;
                    player_set_volume(u->volume);
                    userdata_save_profile(&ctx->store, ctx->store.active_user_idx);
                    ctx->dirty = 1;
                    return;
                }
            }
            break;
        }

        case PAGE_VIDEO:
            for (int i = 0; i < 3 && i < ctx->lib.video_count; i++) {
                if (hit(x, y, 14 + i * 74, 404, 68, 52)) {
                    ctx->cur_video_idx = i;
                    player_start_video(&ctx->lib.videos[i], u->volume);
                    ctx->dirty = 1;
                    return;
                }
            }
            if (hit(x, y, 242, 404, 102, 52) && ctx->lib.video_count > 0) {
                if (pst.is_playing && pst.kind == MEDIA_VIDEO) {
                    player_toggle_pause();
                } else {
                    player_start_video(&ctx->lib.videos[ctx->cur_video_idx], u->volume);
                }
                ctx->dirty = 1;
            } else if (hit(x, y, 352, 404, 78, 52) && ctx->lib.video_count > 0) {
                ctx->cur_video_idx = (ctx->cur_video_idx - 1 + ctx->lib.video_count) % ctx->lib.video_count;
                player_start_video(&ctx->lib.videos[ctx->cur_video_idx], u->volume);
                ctx->dirty = 1;
            } else if (hit(x, y, 438, 404, 78, 52) && ctx->lib.video_count > 0) {
                ctx->cur_video_idx = (ctx->cur_video_idx + 1) % ctx->lib.video_count;
                player_start_video(&ctx->lib.videos[ctx->cur_video_idx], u->volume);
                ctx->dirty = 1;
            } else if (hit(x, y, 524, 404, 68, 52)) {
                player_seek_rel(-3);
            } else if (hit(x, y, 600, 404, 68, 52)) {
                player_seek_rel(3);
            } else if (hit(x, y, 676, 404, 110, 52)) {
                float ns = (pst.speed < 1.2f) ? 1.5f : ((pst.speed < 1.8f) ? 2.0f : 1.0f);
                player_set_speed(ns);
                ctx->dirty = 1;
            }
            break;

        case PAGE_AI_TASTE: {
            const char *gs[4] = {"纯音乐", "Lo-Fi", "民谣", "电子"};
            for (int i = 0; i < 4; i++) {
                if (hit(x, y, 24 + i * 86, 408, 80, 40)) {
                    userdata_toggle_pref_genre(&ctx->store, ctx->store.active_user_idx, gs[i]);
                    refresh_local_taste(ctx);
                    set_toast(ctx, "偏好标签已更新");
                    return;
                }
            }
            if (hit(x, y, 402, 406, 152, 44)) {
                trigger_ai_async(ctx, "taste_analysis", "请根据真实统计和偏好标签解释听歌口味", "");
            } else if (hit(x, y, 564, 406, 100, 44) && ctx->taste_scroll > 0) {
                ctx->taste_scroll--; ctx->dirty = 1;
            } else if (hit(x, y, 674, 406, 100, 44)) {
                ctx->taste_scroll++; ctx->dirty = 1;
            }
            break;
        }

        case PAGE_AI_PLAYLIST:
            if (hit(x, y, 14, 50, 186, 34)) {
                snprintf(ctx->nl_query, sizeof(ctx->nl_query), "给我安排半小时适合写作业的音乐，尽量少人声，不要刚听过的");
                rec_nl_playlist_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx, ctx->nl_query, NULL, &ctx->nl_playlist);
                ctx->dirty = 1;
            } else if (hit(x, y, 206, 50, 174, 34)) {
                snprintf(ctx->nl_query, sizeof(ctx->nl_query), "轻快活力适合运动");
                rec_nl_playlist_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx, ctx->nl_query, NULL, &ctx->nl_playlist);
                ctx->dirty = 1;
            } else if (hit(x, y, 386, 50, 174, 34)) {
                snprintf(ctx->nl_query, sizeof(ctx->nl_query), "深夜治愈睡前放松");
                rec_nl_playlist_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx, ctx->nl_query, NULL, &ctx->nl_playlist);
                ctx->dirty = 1;
            } else if (hit(x, y, 566, 50, 220, 34)) {
                trigger_ai_async(ctx, "nl_playlist", ctx->nl_query, "");
            } else if (hit(x, y, 14, 90, 140, 34)) {
                snprintf(ctx->nl_query, sizeof(ctx->nl_query), "再轻快一点");
                rec_nl_playlist_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx, ctx->nl_query, &ctx->nl_playlist, &ctx->nl_playlist);
                ctx->dirty = 1;
            } else if (hit(x, y, 160, 90, 170, 34)) {
                snprintf(ctx->nl_query, sizeof(ctx->nl_query), "保留第1首，其他重新选");
                rec_nl_playlist_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx, ctx->nl_query, &ctx->nl_playlist, &ctx->nl_playlist);
                ctx->dirty = 1;
            } else if (hit(x, y, 336, 90, 160, 34)) {
                snprintf(ctx->nl_query, sizeof(ctx->nl_query), "换一些没听过的");
                rec_nl_playlist_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx, ctx->nl_query, &ctx->nl_playlist, &ctx->nl_playlist);
                ctx->dirty = 1;
            } else if (hit(x, y, 24, 416, 200, 42)) {
                play_generated_playlist(ctx, &ctx->nl_playlist);
            } else {
                for (int i = 0; i < 6 && i < ctx->nl_playlist.count; i++) {
                    if (hit(x, y, 22, 168 + i * 40, 432, 36)) {
                        int tidx = library_find_track_by_id(&ctx->lib, ctx->nl_playlist.track_ids[i]);
                        if (tidx >= 0) play_track_idx(ctx, tidx, 0);
                        return;
                    }
                }
            }
            break;

        case PAGE_RADIO: {
            int tidx = (ctx->radio.queue_count > 0) ? ctx->radio.queue_indices[ctx->radio.queue_pos] : ctx->cur_track_idx;
            if (hit(x, y, 14, 52, 118, 40)) {
                ctx->radio.mode = RADIO_FAMILIAR;
                rec_radio_build_queue(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &ctx->radio);
                ctx->dirty = 1;
            } else if (hit(x, y, 140, 52, 118, 40)) {
                ctx->radio.mode = RADIO_EXPLORE;
                rec_radio_build_queue(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &ctx->radio);
                ctx->dirty = 1;
            } else if (hit(x, y, 266, 52, 124, 40)) {
                ctx->radio.mode = RADIO_SCENE;
                snprintf(ctx->radio.scene_tag, sizeof(ctx->radio.scene_tag), "学习");
                rec_radio_build_queue(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &ctx->radio);
                ctx->dirty = 1;
            } else if (hit(x, y, 398, 52, 124, 40)) {
                ctx->radio.mode = RADIO_SCENE;
                snprintf(ctx->radio.scene_tag, sizeof(ctx->radio.scene_tag), "夜景");
                rec_radio_build_queue(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &ctx->radio);
                ctx->dirty = 1;
            } else if (hit(x, y, 530, 52, 124, 40)) {
                ctx->radio.mode = RADIO_SCENE;
                snprintf(ctx->radio.scene_tag, sizeof(ctx->radio.scene_tag), "运动");
                rec_radio_build_queue(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &ctx->radio);
                ctx->dirty = 1;
            } else if (hit(x, y, 662, 52, 124, 40)) {
                trigger_ai_async(ctx, "radio_rank", "根据电台模式与实时反馈排序解释", ctx->radio.scene_tag);
            } else if (hit(x, y, 28, 282, 130, 42)) {
                if (pst.is_playing && pst.kind == MEDIA_AUDIO) player_toggle_pause();
                else play_track_idx(ctx, tidx, 0);
                ctx->dirty = 1;
            } else if (hit(x, y, 170, 282, 130, 42)) {
                play_next_in_context(ctx, 1);
            } else if (hit(x, y, 312, 282, 134, 42)) {
                ctx->radio_show_reason = !ctx->radio_show_reason;
                ctx->dirty = 1;
            } else if (hit(x, y, 14, 348, 140, 114)) {
                rec_radio_apply_feedback(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &ctx->radio, tidx, "like");
                ctx->dirty = 1;
            } else if (hit(x, y, 166, 348, 140, 114)) {
                rec_radio_apply_feedback(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &ctx->radio, tidx, "less");
                play_next_in_context(ctx, 0);
            } else if (hit(x, y, 318, 348, 142, 114)) {
                rec_radio_apply_feedback(&ctx->lib, &ctx->store, ctx->store.active_user_idx, &ctx->radio, tidx, "switch_style");
                play_next_in_context(ctx, 0);
            }
            break;
        }

        case PAGE_DUAL_USER:
            if (hit(x, y, 14, 52, 142, 34)) {
                userdata_apply_quick_onboarding(&ctx->store, 0, "study_calm");
                rec_dual_playlist_local(&ctx->lib, &ctx->store, ctx->dual_bias, &ctx->dual_playlist, ctx->dual_summary, sizeof(ctx->dual_summary));
                set_toast(ctx, "已设用户A: 静心学习偏好");
            } else if (hit(x, y, 162, 52, 142, 34)) {
                userdata_apply_quick_onboarding(&ctx->store, 0, "folk_pop");
                rec_dual_playlist_local(&ctx->lib, &ctx->store, ctx->dual_bias, &ctx->dual_playlist, ctx->dual_summary, sizeof(ctx->dual_summary));
                set_toast(ctx, "已设用户A: 民谣流行偏好");
            } else if (hit(x, y, 318, 52, 142, 34)) {
                userdata_apply_quick_onboarding(&ctx->store, 1, "energy_elec");
                rec_dual_playlist_local(&ctx->lib, &ctx->store, ctx->dual_bias, &ctx->dual_playlist, ctx->dual_summary, sizeof(ctx->dual_summary));
                set_toast(ctx, "已设用户B: 动感电子偏好");
            } else if (hit(x, y, 466, 52, 142, 34)) {
                userdata_apply_quick_onboarding(&ctx->store, 1, "folk_pop");
                rec_dual_playlist_local(&ctx->lib, &ctx->store, ctx->dual_bias, &ctx->dual_playlist, ctx->dual_summary, sizeof(ctx->dual_summary));
                set_toast(ctx, "已设用户B: 民谣流行偏好");
            } else if (hit(x, y, 622, 52, 164, 34)) {
                play_generated_playlist(ctx, &ctx->dual_playlist);
            } else if (hit(x, y, 14, 92, 180, 36)) {
                ctx->dual_bias = DUAL_BIAS_A;
                rec_dual_playlist_local(&ctx->lib, &ctx->store, ctx->dual_bias, &ctx->dual_playlist, ctx->dual_summary, sizeof(ctx->dual_summary));
                ctx->dirty = 1;
            } else if (hit(x, y, 202, 92, 180, 36)) {
                ctx->dual_bias = DUAL_BALANCED;
                rec_dual_playlist_local(&ctx->lib, &ctx->store, ctx->dual_bias, &ctx->dual_playlist, ctx->dual_summary, sizeof(ctx->dual_summary));
                ctx->dirty = 1;
            } else if (hit(x, y, 390, 92, 180, 36)) {
                ctx->dual_bias = DUAL_BIAS_B;
                rec_dual_playlist_local(&ctx->lib, &ctx->store, ctx->dual_bias, &ctx->dual_playlist, ctx->dual_summary, sizeof(ctx->dual_summary));
                ctx->dirty = 1;
            } else if (hit(x, y, 578, 92, 208, 36)) {
                trigger_ai_async(ctx, "dual_playlist", ctx->dual_summary, "");
            }
            break;

        case PAGE_MUSIC_PHOTO:
            for (int i = 0; i < PHOTO_THEME_CNT; i++) {
                if (hit(x, y, 458 + (i % 3) * 110, 80 + (i / 3) * 42, 104, 36)) {
                    ctx->mp_theme_idx = i;
                    rec_photo_music_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx,
                                          PHOTO_THEMES[ctx->mp_theme_idx], ctx->mp_nl_tweak, &ctx->mp_playlist);
                    if (ctx->mp_playing) play_generated_playlist(ctx, &ctx->mp_playlist);
                    ctx->dirty = 1;
                    return;
                }
            }
            if (hit(x, y, 458, 194, 80, 36)) ctx->mp_nl_tweak[0] = '\0';
            else if (hit(x, y, 544, 194, 80, 36)) snprintf(ctx->mp_nl_tweak, sizeof(ctx->mp_nl_tweak), "轻快");
            else if (hit(x, y, 630, 194, 74, 36)) snprintf(ctx->mp_nl_tweak, sizeof(ctx->mp_nl_tweak), "舒缓");
            else if (hit(x, y, 710, 194, 76, 36)) snprintf(ctx->mp_nl_tweak, sizeof(ctx->mp_nl_tweak), "纯音乐");
            else if (hit(x, y, 458, 244, 160, 42)) {
                ctx->mp_playing = !ctx->mp_playing;
                ctx->mp_slide_acc = 0;
                if (ctx->mp_playing) {
                    rec_photo_music_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx,
                                          PHOTO_THEMES[ctx->mp_theme_idx], ctx->mp_nl_tweak, &ctx->mp_playlist);
                    play_generated_playlist(ctx, &ctx->mp_playlist);
                } else {
                    ListenEvent ev;
                    player_stop(END_STOP_EXIT, &ev);
                    record_listen_event(ctx, &ev);
                }
                ctx->dirty = 1;
                return;
            } else if (hit(x, y, 626, 244, 160, 42)) {
                play_next_in_context(ctx, 1);
                return;
            } else if (hit(x, y, 458, 294, 104, 38) && ctx->lib.photo_count > 0) {
                ctx->mp_photo_idx = (ctx->mp_photo_idx - 1 + ctx->lib.photo_count) % ctx->lib.photo_count;
                ctx->dirty = 1;
                return;
            } else if (hit(x, y, 570, 294, 104, 38) && ctx->lib.photo_count > 0) {
                ctx->mp_photo_idx = (ctx->mp_photo_idx + 1) % ctx->lib.photo_count;
                ctx->dirty = 1;
                return;
            } else if (hit(x, y, 682, 294, 104, 38)) {
                player_toggle_pause();
                ctx->dirty = 1;
                return;
            }
            rec_photo_music_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx,
                                  PHOTO_THEMES[ctx->mp_theme_idx], ctx->mp_nl_tweak, &ctx->mp_playlist);
            ctx->dirty = 1;
            break;

        case PAGE_REPORT:
            if (hit(x, y, 14, 52, 124, 38)) {
                ctx->report_weekly = 0;
                refresh_report_view(ctx);
                ctx->dirty = 1;
            } else if (hit(x, y, 146, 52, 124, 38)) {
                ctx->report_weekly = 1;
                refresh_report_view(ctx);
                ctx->dirty = 1;
            } else if (hit(x, y, 282, 52, 160, 38)) {
                trigger_ai_async(ctx, "report_summary", ctx->report_weekly ? "本周报告" : "今日报告", "");
            } else if (hit(x, y, 452, 52, 168, 38)) {
                char out_bmp[320];
                snprintf(out_bmp, sizeof(out_bmp), "%s/data/report_%s_%ld.bmp",
                         ctx->base_dir, u->id, (long)time(NULL));
                ui_render(ctx);
                if (gfx_save_bmp(out_bmp) == 0) {
                    snprintf(ctx->export_msg, sizeof(ctx->export_msg), "已导出报告图片:\n%s", out_bmp);
                    set_toast(ctx, "报告图片导出成功");
                } else {
                    snprintf(ctx->export_msg, sizeof(ctx->export_msg), "导出报告图片失败");
                }
                ctx->dirty = 1;
            } else if (hit(x, y, 630, 52, 156, 38)) {
                refresh_report_view(ctx);
                set_toast(ctx, "AI DJ 导语已从本地缓存/规则更新");
            }
            break;

        case PAGE_SETTINGS:
            if (hit(x, y, 20, 64, 240, 56)) {
                toggle_active_user(ctx);
            } else if (hit(x, y, 280, 64, 240, 56)) {
                u->theme = (u->theme == THEME_DARK) ? THEME_LIGHT : THEME_DARK;
                userdata_save_profile(&ctx->store, ctx->store.active_user_idx);
                ctx->dirty = 1;
            } else if (hit(x, y, 540, 64, 240, 56)) {
                u->is_test_mode = !u->is_test_mode;
                userdata_save_profile(&ctx->store, ctx->store.active_user_idx);
                sync_player_context(ctx);
                ctx->dirty = 1;
            } else if (hit(x, y, 20, 140, 240, 56)) {
                library_scan(&ctx->lib, ctx->base_dir);
                set_toast(ctx, "曲库/视频/相册重扫完成");
            } else if (hit(x, y, 280, 140, 240, 56)) {
                userdata_clear_user_data(&ctx->store, ctx->store.active_user_idx);
                refresh_local_taste(ctx);
                refresh_report_view(ctx);
                set_toast(ctx, "已清空当前用户数据");
            } else if (hit(x, y, 540, 140, 240, 56)) {
                ctx->quit_requested = 1;
            }
            break;

        default:
            break;
    }
}

void ui_handle_text_line(AppContext *ctx, const char *line)
{
    if (!line || !line[0]) return;
    if (ctx->page == PAGE_MUSIC) {
        snprintf(ctx->music_search, sizeof(ctx->music_search), "%s", line);
        ctx->music_tab = 0;
        ctx->music_page_idx = 0;
        set_toast(ctx, "已应用曲库关键词筛选");
    } else if (ctx->page == PAGE_MUSIC_PHOTO) {
        snprintf(ctx->mp_nl_tweak, sizeof(ctx->mp_nl_tweak), "%s", line);
        rec_photo_music_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx,
                              PHOTO_THEMES[ctx->mp_theme_idx], ctx->mp_nl_tweak, &ctx->mp_playlist);
        set_toast(ctx, "已按自然语言调整配乐");
    } else {
        snprintf(ctx->nl_query, sizeof(ctx->nl_query), "%s", line);
        rec_nl_playlist_local(&ctx->lib, &ctx->store, ctx->store.active_user_idx,
                              ctx->nl_query, ctx->nl_has_result ? &ctx->nl_playlist : NULL,
                              &ctx->nl_playlist);
        ctx->nl_has_result = 1;
        ctx->page = PAGE_AI_PLAYLIST;
        set_toast(ctx, "已收到自然语言要求并生成歌单");
    }
    ctx->dirty = 1;
}

void ui_tick(AppContext *ctx, double dt_sec)
{
    ListenEvent end_ev;
    int ended = player_tick(dt_sec, &end_ev);
    if (ended) {
        if (end_ev.track_id[0]) {
            record_listen_event(ctx, &end_ev);
            if (end_ev.end_reason == END_NATURAL &&
                (ctx->page == PAGE_MUSIC || ctx->page == PAGE_RADIO || ctx->page == PAGE_MUSIC_PHOTO)) {
                play_next_in_context(ctx, 1);
            }
        }
        ctx->dirty = 1;
    }

    PlayerStatus pst = player_get_status();
    if (ctx->page == PAGE_VIDEO && pst.is_playing && pst.kind == MEDIA_VIDEO) {
        if (player_has_new_video_frame(ctx->last_vid_seq)) {
            ctx->dirty = 1;
        }
    }

    const Track *cur_t = (ctx->cur_track_idx >= 0 && ctx->cur_track_idx < ctx->lib.track_count)
                             ? &ctx->lib.tracks[ctx->cur_track_idx]
                             : NULL;
    static int prev_wf_ready = 0;
    int wf_ready = (cur_t && player_is_waveform_ready(cur_t->id)) ? 1 : 0;
    if (wf_ready && !prev_wf_ready && ctx->page == PAGE_MUSIC) {
        ctx->dirty = 1;
    }
    prev_wf_ready = wf_ready;
    if (wf_ready) {
        uint8_t target[WAVE_BANDS] = {0};
        double qpos = (pst.is_playing && pst.kind == MEDIA_AUDIO) ? pst.pos_sec : 2.5;
        if (player_get_spectrum_at(cur_t->id, qpos, target)) {
            float atk = (float)(dt_sec * 18.0);
            float rel = (float)(dt_sec * 9.0);
            float pdrop = (float)(dt_sec * 24.0);
            if (atk > 0.75f) atk = 0.75f;
            if (rel > 0.45f) rel = 0.45f;
            for (int b = 0; b < WAVE_BANDS; b++) {
                float tgt = (pst.is_playing && !pst.is_paused)
                                ? (float)target[b]
                                : (float)target[b] * 0.50f;
                if (tgt > ctx->vis_bars[b]) {
                    ctx->vis_bars[b] += (tgt - ctx->vis_bars[b]) * atk;
                } else {
                    ctx->vis_bars[b] += (tgt - ctx->vis_bars[b]) * rel;
                }
                if (ctx->vis_bars[b] >= ctx->vis_peaks[b]) {
                    ctx->vis_peaks[b] = ctx->vis_bars[b];
                } else {
                    ctx->vis_peaks[b] -= pdrop;
                    if (ctx->vis_peaks[b] < ctx->vis_bars[b]) {
                        ctx->vis_peaks[b] = ctx->vis_bars[b];
                    }
                }
            }
        }
    }
    if (pst.is_playing && pst.kind == MEDIA_AUDIO && !pst.is_paused) {
        UserProfile *u = userdata_active(&ctx->store);
        u->last_pos_sec = (int)pst.pos_sec;
        if (ctx->sleep_timer_sec > 0) {
            ctx->sleep_elapsed_sec += dt_sec;
            if (ctx->sleep_elapsed_sec >= (double)ctx->sleep_timer_sec) {
                ListenEvent ev;
                player_stop(END_STOP_EXIT, &ev);
                record_listen_event(ctx, &ev);
                ctx->sleep_timer_sec = 0;
                ctx->sleep_elapsed_sec = 0;
                set_toast(ctx, "定时停止时间到，已停止播放");
            }
        }
        ctx->dirty = 1;
    }

    if (ctx->page == PAGE_PHOTO && ctx->photo_auto && ctx->lib.photo_count > 1) {
        ctx->photo_timer_acc += dt_sec;
        int iv = userdata_active_const(&ctx->store)->slide_interval_sec;
        if (ctx->photo_timer_acc >= (double)iv) {
            ctx->photo_timer_acc = 0.0;
            ctx->photo_idx = (ctx->photo_idx + 1) % ctx->lib.photo_count;
            ctx->dirty = 1;
        }
    }
    if (ctx->page == PAGE_MUSIC_PHOTO && ctx->mp_playing && ctx->lib.photo_count > 1) {
        ctx->mp_slide_acc += dt_sec;
        if (ctx->mp_slide_acc >= 3.0) {
            ctx->mp_slide_acc = 0.0;
            ctx->mp_photo_idx = (ctx->mp_photo_idx + 1) % ctx->lib.photo_count;
            ctx->dirty = 1;
        }
    }

    if (ctx->pending_ai_task[0] && !ai_client_is_loading()) {
        AiResult res;
        ai_client_get_result(&res);
        if (res.status == AI_DONE_REAL || res.status == AI_DONE_LOCAL_FALLBACK || res.status == AI_ERROR) {
            if (strcmp(ctx->pending_ai_task, "taste_analysis") == 0) {
                if (res.status == AI_DONE_REAL && res.summary[0]) {
                    snprintf(ctx->taste_ai_text, sizeof(ctx->taste_ai_text), "%s", res.summary);
                    snprintf(ctx->taste_source_label, sizeof(ctx->taste_source_label), "%s", res.status_msg);
                    ai_client_save_cached_analysis(userdata_active(&ctx->store)->id, res.summary);
                } else {
                    refresh_local_taste(ctx);
                    snprintf(ctx->taste_source_label, sizeof(ctx->taste_source_label), "%s", res.status_msg);
                }
            } else if (strcmp(ctx->pending_ai_task, "nl_playlist") == 0) {
                if (res.status == AI_DONE_REAL && res.track_count > 0) {
                    const char *ids[MAX_PLAYLIST_ITEMS];
                    const char *rs[MAX_PLAYLIST_ITEMS];
                    for (int i = 0; i < res.track_count; i++) {
                        ids[i] = res.track_ids[i];
                        rs[i] = res.track_reasons[i];
                    }
                    rec_finalize_playlist(&ctx->lib, ids, rs, res.track_count,
                                          "AI自然语言歌单", res.summary, res.warning, res.dj_intro,
                                          1, 0, &ctx->nl_playlist);
                    if (res.dj_intro[0]) {
                        char key[128];
                        snprintf(key, sizeof(key), "%s_%d_%s", userdata_active(&ctx->store)->id,
                                 ctx->nl_playlist.count, ctx->nl_playlist.count > 0 ? ctx->nl_playlist.track_ids[0] : "none");
                        ai_client_save_dj_cache(key, res.dj_intro);
                        snprintf(ctx->report_dj_text, sizeof(ctx->report_dj_text), "%s", res.dj_intro);
                        snprintf(ctx->report_dj_src, sizeof(ctx->report_dj_src), "AI实时生成并缓存");
                    }
                    set_toast(ctx, "AI 已生成自然语言歌单");
                } else {
                    set_toast(ctx, res.status_msg);
                }
            } else if (strcmp(ctx->pending_ai_task, "radio_rank") == 0) {
                if (res.status == AI_DONE_REAL && res.track_count > 0) {
                    int nq = 0;
                    for (int i = 0; i < res.track_count && nq < MAX_TRACKS; i++) {
                        int tidx = library_find_track_by_id(&ctx->lib, res.track_ids[i]);
                        if (tidx >= 0) {
                            ctx->radio.queue_indices[nq] = tidx;
                            snprintf(ctx->radio.queue_reasons[nq], 160, "%s",
                                     res.track_reasons[i][0] ? res.track_reasons[i] : "AI电台精选排序");
                            nq++;
                        }
                    }
                    if (nq > 0) {
                        ctx->radio.queue_count = nq;
                        ctx->radio.queue_pos = 0;
                        snprintf(ctx->radio.current_reason, sizeof(ctx->radio.current_reason), "%s",
                                 res.summary[0] ? res.summary : ctx->radio.queue_reasons[0]);
                        set_toast(ctx, "AI 已完成私人电台重排");
                    }
                } else {
                    set_toast(ctx, res.status_msg);
                }
            } else if (strcmp(ctx->pending_ai_task, "dual_playlist") == 0) {
                if (res.status == AI_DONE_REAL && res.track_count > 0) {
                    const char *ids[MAX_PLAYLIST_ITEMS];
                    const char *rs[MAX_PLAYLIST_ITEMS];
                    for (int i = 0; i < res.track_count; i++) {
                        ids[i] = res.track_ids[i];
                        rs[i] = res.track_reasons[i];
                    }
                    rec_finalize_playlist(&ctx->lib, ids, rs, res.track_count,
                                          "AI双人共同歌单", res.summary, res.warning, res.dj_intro,
                                          1, 0, &ctx->dual_playlist);
                    if (res.summary[0]) {
                        snprintf(ctx->dual_summary, sizeof(ctx->dual_summary), "%.250s", res.summary);
                    }
                    set_toast(ctx, "AI 已生成双人协调歌单");
                } else {
                    set_toast(ctx, res.status_msg);
                }
            } else if (strcmp(ctx->pending_ai_task, "report_summary") == 0) {
                if (res.status == AI_DONE_REAL && res.summary[0]) {
                    snprintf(ctx->report_ai_text, sizeof(ctx->report_ai_text), "%s", res.summary);
                    if (res.dj_intro[0]) {
                        snprintf(ctx->report_dj_text, sizeof(ctx->report_dj_text), "%s", res.dj_intro);
                        snprintf(ctx->report_dj_src, sizeof(ctx->report_dj_src), "AI实时生成");
                    }
                    set_toast(ctx, "AI 听歌报告总结已更新");
                } else {
                    set_toast(ctx, res.status_msg);
                }
            } else {
                set_toast(ctx, res.status_msg);
            }
            ctx->pending_ai_task[0] = '\0';
            ctx->dirty = 1;
        }
    }

    if (ctx->toast_ttl > 0.0) {
        ctx->toast_ttl -= dt_sec;
        if (ctx->toast_ttl <= 0.0) {
            ctx->toast_ttl = 0.0;
            ctx->toast[0] = '\0';
            ctx->dirty = 1;
        }
    }
    static time_t last_sec = 0;
    time_t now = time(NULL);
    if (now != last_sec) {
        last_sec = now;
        ctx->dirty = 1;
    }
}

int ui_self_render_all_pages(AppContext *ctx, const char *out_dir)
{
    const char *names[12] = {
        "01_home", "02_photo", "03_music", "04_video",
        "05_ai_taste", "06_ai_playlist", "07_radio", "08_dual_user",
        "09_music_photo", "10_report", "11_team", "12_settings"
    };
    PageId saved = ctx->page;
    for (int i = 0; i < 12; i++) {
        ctx->page = (PageId)i;
        ui_render(ctx);
        char path[320];
        snprintf(path, sizeof(path), "%s/%s.bmp", out_dir, names[i]);
        if (gfx_save_bmp(path) != 0) return -1;
    }
    ctx->page = saved;
    return 0;
}

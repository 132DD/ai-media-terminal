#include "common.h"
#include "lcd_gfx.h"
#include "font_utf8.h"
#include "player.h"
#include "library.h"
#include "user_data.h"
#include "recommender.h"
#include "ai_client.h"
#include "ui_pages.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; printf("  [PASS] %s\n", msg); } \
    else { g_fail++; printf("  [FAIL] %s (line %d)\n", msg, __LINE__); } \
} while(0)

int main(void)
{
    const char *base_dir = ".";
    printf("============================================================\n");
    printf(" AI 个性化多媒体终端 - 自动化功能与边界验证套件\n");
    printf("============================================================\n");

    gfx_init(1);
    font_init("./assets/fonts/zh_font16.bin", "./assets/fonts/zh_font24.bin");
    player_init();
    ai_client_init(base_dir);

    /* 1. 曲库扫描、视频、相册、LRC解析引擎、空目录容错 */
    printf("\n[Test 1] 曲库/视频/相册扫描、搜索筛选、LRC与空目录容错\n");
    MediaLibrary lib;
    library_scan(&lib, base_dir);
    CHECK(lib.track_count >= 5, "曲库扫描 >= 5 首曲目");
    CHECK(lib.video_count >= 3, "视频扫描 >= 3 个独立视频");
    CHECK(lib.photo_count >= 6, "相册扫描 >= 6 张主题图片");

    int hits[MAX_TRACKS];
    int n_genre = library_filter_tracks(&lib, "", "国风", hits, MAX_TRACKS);
    int n_search = library_filter_tracks(&lib, "秋叶", "全部", hits, MAX_TRACKS);
    CHECK(n_genre >= 1 && n_search >= 1, "风格筛选与中文关键词搜索生效");

    int lrc_idx = -1;
    for (int i = 0; i < lib.track_count; i++) {
        if (lib.tracks[i].lrc_path[0]) { lrc_idx = i; break; }
    }
    LyricLine lines[MAX_LYRIC_LINES];
    int lcnt = (lrc_idx >= 0) ? library_load_lrc(lib.tracks[lrc_idx].lrc_path, lines, MAX_LYRIC_LINES) : 0;
    int act_idx = -1;
    const char *act_txt = library_active_lyric(lines, lcnt, 6000, &act_idx);
    CHECK(lcnt >= 3 && act_idx >= 1 && act_txt[0] != '\0', "LRC 时间戳解析与同步歌词查找正确");

    MediaLibrary empty_lib;
    library_scan(&empty_lib, "/tmp/non_existent_dir_12345");
    CHECK(empty_lib.track_count == 0 && empty_lib.photo_count == 0, "空/缺失目录不崩溃");

    /* 2. 相册首尾循环与轮播间隔 */
    printf("\n[Test 2] 相册首尾循环与轮播间隔\n");
    AppContext *ctx = (AppContext *)calloc(1, sizeof(AppContext));
    ui_init(ctx, base_dir);
    userdata_clear_user_data(&ctx->store, 0);
    ctx->page = PAGE_PHOTO;
    ctx->photo_idx = 0;
    ui_handle_touch(ctx, 620, 70); /* 上一张 -> 最后一张 */
    CHECK(ctx->photo_idx == ctx->lib.photo_count - 1, "相册第1张点上一张正确循环到最后1张");
    ui_handle_touch(ctx, 620, 125); /* 下一张 -> 回到 0 */
    CHECK(ctx->photo_idx == 0, "相册最后1张点下一张正确回到第1张(不跳过)");
    ui_handle_touch(ctx, 620, 250); /* 切换轮播间隔 4->6 */
    CHECK(userdata_active_const(&ctx->store)->slide_interval_sec == 6, "轮播间隔切换生效");

    /* 3. 真实 PCM 音频 10Hz 频谱分析、异步缓存与插值查询 */
    printf("\n[Test 3] 真实 PCM 音频 10Hz 波形、8频段能量与实时插值\n");
    static WaveformData wf1, wf2;
    int r1 = player_load_or_compute_waveform(&lib.tracks[0], "./data/waveforms", &wf1);
    int r2 = player_load_or_compute_waveform(&lib.tracks[4], "./data/waveforms", &wf2);
    int min_sc = wf1.slice_count < wf2.slice_count ? wf1.slice_count : wf2.slice_count;
    int diff = 0;
    for (int s = 0; s < min_sc; s++) {
        if (wf1.energy[s] != wf2.energy[s]) diff++;
    }
    CHECK(r1 == 0 && r2 == 0 && wf1.valid && wf2.valid &&
          wf1.fps == 10 && wf1.slice_count >= 150 && wf2.slice_count >= 150 && diff > 20,
          "10Hz 高分辨率真实 PCM 频谱帧数达标且不同曲风波形显著不同");

    player_request_waveform_async(&lib.tracks[0], "./data/waveforms");
    uint8_t b10[WAVE_BANDS] = {0}, b10_1[WAVE_BANDS] = {0}, b15[WAVE_BANDS] = {0};
    int rd0 = player_is_waveform_ready(lib.tracks[0].id);
    int g10 = player_get_spectrum_at(lib.tracks[0].id, 10.0, b10);
    int g10_1 = player_get_spectrum_at(lib.tracks[0].id, 10.1, b10_1);
    int g15 = player_get_spectrum_at(lib.tracks[0].id, 15.0, b15);
    int sum10 = 0;
    for (int b = 0; b < WAVE_BANDS; b++) sum10 += b10[b];
    CHECK(rd0 == 1 && g10 == 1 && g10_1 == 1 && g15 == 1 && sum10 > 0 &&
          (memcmp(b10, b15, WAVE_BANDS) != 0 || memcmp(b10, b10_1, WAVE_BANDS) != 0),
          "10Hz WFV2 异步缓存秒级加载且 10.0s/10.1s/15.0s 插值频谱实时变化");

    /* 4. 真实数据统计严谨性 + 多用户严格隔离 + 重启恢复 */
    printf("\n[Test 4] 听歌统计严谨性、多用户隔离与持久化恢复\n");
    userdata_clear_user_data(&ctx->store, 0);
    userdata_clear_user_data(&ctx->store, 1);

    /* 用户A：1条正式完播(22s) + 1条测试模式(100s) + 1条拖至结尾(18s) + 收藏C01 */
    ListenEvent e_real = {"user_a", "L01", 22, 24, 0, END_NATURAL, 0, time(NULL)};
    ListenEvent e_test = {"user_a", "C02", 100, 302, 0, END_NATURAL, 1, time(NULL)};
    ListenEvent e_seek = {"user_a", "C01", 18, 183, 1, END_NATURAL, 0, time(NULL)};
    userdata_append_event(&ctx->store, &e_real);
    userdata_append_event(&ctx->store, &e_test);
    userdata_append_event(&ctx->store, &e_seek);
    userdata_toggle_fav(&ctx->store, 0, "C01");

    /* 用户B：仅收藏 L01 */
    userdata_toggle_fav(&ctx->store, 1, "L01");

    UserStats stA, stB;
    rec_compute_stats(&lib, &ctx->store, 0, &stA);
    rec_compute_stats(&lib, &ctx->store, 1, &stB);
    CHECK(stA.total_real_sec == 40 && stA.total_real_plays == 2, "测试模式(test=1)被严格排除在用户A真实统计外");
    CHECK(stA.complete_plays == 1, "拖动到结尾(seeked_to_end=1)不算作完整收听");
    CHECK(userdata_is_fav(&ctx->store.users[0], "C01") && !userdata_is_fav(&ctx->store.users[0], "L01"), "用户A收藏独立");
    CHECK(userdata_is_fav(&ctx->store.users[1], "L01") && !userdata_is_fav(&ctx->store.users[1], "C01"), "用户B收藏与A完全隔离");
    CHECK(stB.total_real_plays == 0 && stB.sparse_data == 1, "用户B统计完全独立且正确标记数据不足");

    /* 重启后重新加载配置恢复 */
    UserDataStore reloaded;
    userdata_init(&reloaded, "./data");
    CHECK(userdata_is_fav(&reloaded.users[0], "C01") && userdata_is_fav(&reloaded.users[1], "L01"), "重启后双用户设置与收藏完整恢复");

    /* 5. 自然语言歌单约束校验与多轮微调 */
    printf("\n[Test 5] 自然语言歌单校验与多轮微调\n");
    GeneratedPlaylist nl1, nl2;
    rec_nl_playlist_local(&lib, &ctx->store, 0, "给我安排半小时适合写作业的音乐，尽量少人声，不要刚听过的", NULL, &nl1);
    int all_exist = (nl1.count > 0);
    for (int i = 0; i < nl1.count; i++) {
        if (library_find_track_by_id(&lib, nl1.track_ids[i]) < 0) all_exist = 0;
    }
    CHECK(all_exist && nl1.warning[0] != '\0', "NL歌单曲目均真实存在于曲库，且半小时不足时明确反馈实际差距(不编造时长)");

    char kept_first[16];
    snprintf(kept_first, sizeof(kept_first), "%s", nl1.track_ids[0]);
    rec_nl_playlist_local(&lib, &ctx->store, 0, "保留第1首，其他重新选，换一些没听过的", &nl1, &nl2);
    CHECK(nl2.count > 0 && strcmp(nl2.track_ids[0], kept_first) == 0, "多轮微调“保留第1首，其他重选”生效");

    /* 6. 私人电台反馈即时改变后续队列 */
    printf("\n[Test 6] 私人电台反馈改变后续候选队列\n");
    RadioState radio;
    memset(&radio, 0, sizeof(radio));
    radio.mode = RADIO_FAMILIAR;
    rec_radio_build_queue(&lib, &ctx->store, 0, &radio);
    int first_before = radio.queue_indices[0];
    rec_radio_apply_feedback(&lib, &ctx->store, 0, &radio, first_before, "less");
    CHECK(radio.queue_count > 0 && radio.queue_indices[0] != first_before && radio.feedback_seq == 1,
          "电台【减少这类】反馈立即移除/降权该曲并改变后续队列");

    /* 7. 双人共同歌单权重差异 */
    printf("\n[Test 7] 双人共同歌单权重调节差异\n");
    userdata_apply_quick_onboarding(&ctx->store, 0, "study_calm");
    userdata_apply_quick_onboarding(&ctx->store, 1, "folk_pop");
    GeneratedPlaylist pl_a, pl_b;
    char sum_a[256], sum_b[256];
    rec_dual_playlist_local(&lib, &ctx->store, DUAL_BIAS_A, &pl_a, sum_a, sizeof(sum_a));
    rec_dual_playlist_local(&lib, &ctx->store, DUAL_BIAS_B, &pl_b, sum_b, sizeof(sum_b));
    CHECK(pl_a.count > 0 && pl_b.count > 0 && strcmp(pl_a.track_ids[0], pl_b.track_ids[0]) != 0,
          "偏A权重与偏B权重生成的共同歌单首曲目明显不同");

    /* 8. 音乐相册联动与听歌报告图片导出 */
    printf("\n[Test 8] 音乐相册联动与报告BMP图片导出\n");
    GeneratedPlaylist mp_pl;
    rec_photo_music_local(&lib, &ctx->store, 0, "校园回忆", "", &mp_pl);
    CHECK(mp_pl.count > 0 && strstr(mp_pl.summary, "基于用户所选主题") != NULL,
          "音乐相册联动选曲有效且诚实标注按用户所选主题配乐");

    ctx->page = PAGE_REPORT;
    ui_render(ctx);
    const char *rep_bmp = "./data/test_report_export.bmp";
    remove(rep_bmp);
    int save_rc = gfx_save_bmp(rep_bmp);
    CHECK(save_rc == 0 && access(rep_bmp, R_OK) == 0, "听歌报告成功导出为 800x480 BMP 图片");

    ctx->page = PAGE_MUSIC;
    ui_handle_touch(ctx, 436, 406);
    int v0 = userdata_active_const(&ctx->store)->volume;
    ui_handle_touch(ctx, 556, 406);
    int v50 = userdata_active_const(&ctx->store)->volume;
    ui_handle_touch(ctx, 676, 406);
    int v100 = userdata_active_const(&ctx->store)->volume;
    ui_handle_touch(ctx, 616, 406);
    CHECK(v0 == 0 && v50 == 50 && v100 == 100 && userdata_active_const(&ctx->store)->volume == 75,
          "音乐控制台音量滑块支持任意位置定位与拖动(0%-100%)");

    /* 9. AI 桥接未配置/断网/超时降级（非阻塞 + 明确标识） */
    printf("\n[Test 9] AI 适配桥接未配置降级与异步非阻塞\n");
    AiResult aires;
    ai_client_request("taste_analysis", &lib, &ctx->store, 0, &stA, "测试降级", "");
    int waited_ms = 0;
    while (ai_client_is_loading() && waited_ms < 5000) {
        struct timespec ts = {0, 50000000};
        nanosleep(&ts, NULL);
        waited_ms += 50;
    }
    ai_client_get_result(&aires);
    CHECK(aires.status == AI_DONE_LOCAL_FALLBACK, "未配置密钥时 ai_bridge 返回明确 local_fallback 状态（不冒充 AI 已接通）");

    /* 10. 真实 MPlayer Slave 播放、暂停、继续、精准时长与子进程隔离清理 */
    printf("\n[Test 10] MPlayer Slave 真实子进程播放/暂停/继续/精准时长验证\n");
    player_set_session_context("user_a", 1);
    int p_rc = player_start_audio(&lib.tracks[0], 0, 20);
    CHECK(p_rc == 0, "启动真实 mplayer -slave 播放音频");
    if (p_rc == 0) {
        struct timespec step = {0, 100000000}; /* 100ms */
        for (int k = 0; k < 10; k++) { nanosleep(&step, NULL); player_tick(0.1, NULL); }
        player_toggle_pause();
        double paused_at = player_get_status().listened_sec;
        for (int k = 0; k < 10; k++) { nanosleep(&step, NULL); player_tick(0.1, NULL); }
        double after_pause = player_get_status().listened_sec;
        CHECK(after_pause - paused_at < 0.05, "暂停期间不计入真实收听时长");
        player_toggle_pause();
        for (int k = 0; k < 5; k++) { nanosleep(&step, NULL); player_tick(0.1, NULL); }
        ListenEvent ev_done;
        player_stop(END_STOP_EXIT, &ev_done);
        CHECK(ev_done.listened_sec >= 1 && ev_done.end_reason == END_STOP_EXIT && !player_get_status().is_playing,
              "暂停继续与仅终止本项目子进程清理完成");
    }

    /* 11. 内嵌帧缓冲视频解码测试（无外部弹窗） */
    printf("\n[Test 11] 内嵌帧缓冲视频解码 (YUV4MPEG -> 560x316 RGB，无弹窗)\n");
    int v_rc = player_start_video(&lib.videos[0], 10);
    CHECK(v_rc == 0, "启动内嵌式视频解码子进程");
    if (v_rc == 0) {
        uint32_t *vbuf = (uint32_t *)malloc(VIDEO_STAGE_W * VIDEO_STAGE_H * sizeof(uint32_t));
        int vw = 0, vh = 0, got_frame = 0;
        uint32_t vseq = 0;
        for (int t = 0; t < 30; t++) {
            struct timespec ts = {0, 100000000};
            nanosleep(&ts, NULL);
            if (player_has_new_video_frame(0) &&
                player_copy_video_frame(vbuf, &vw, &vh, &vseq)) {
                got_frame = 1;
                break;
            }
        }
        int non_black = 0;
        if (got_frame && vw == VIDEO_STAGE_W && vh == VIDEO_STAGE_H) {
            for (int i = 0; i < vw * vh; i += 97) {
                if ((vbuf[i] & 0x00FFFFFF) != 0) { non_black = 1; break; }
            }
        }
        CHECK(got_frame && vw == VIDEO_STAGE_W && vh == VIDEO_STAGE_H && non_black,
              "成功从 YUV4MPEG 管道解码出真实 560x316 非黑屏视频帧");
        player_stop(END_STOP_EXIT, NULL);
        free(vbuf);
    }

    /* 12. 离屏渲染全部 12 页验证 */
    printf("\n[Test 12] 离屏渲染全部 12 个功能页面\n");
    ui_init(ctx, base_dir);
    int sr_rc = ui_self_render_all_pages(ctx, "./data/preview_check");
    CHECK(sr_rc == 0, "12 个功能页面全部无崩溃渲染并导出预览图");

    /* 清理测试痕迹（保留示例用户初始清空后的干净状态） */
    userdata_clear_user_data(&ctx->store, 0);
    userdata_clear_user_data(&ctx->store, 1);
    free(ctx);
    ai_client_cleanup();
    player_cleanup();
    font_cleanup();
    gfx_cleanup();

    printf("\n============================================================\n");
    printf(" 测试总结: PASS=%d, FAIL=%d\n", g_pass, g_fail);
    printf("============================================================\n");
    return g_fail == 0 ? 0 : 1;
}

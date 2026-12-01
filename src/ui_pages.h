#ifndef UI_PAGES_H
#define UI_PAGES_H

#include "common.h"
#include "library.h"
#include "user_data.h"
#include "player.h"

typedef struct {
    char base_dir[256];
    PageId page;
    MediaLibrary lib;
    UserDataStore store;

    /* 相册状态 */
    int photo_idx;
    int photo_auto;
    double photo_timer_acc;

    /* 音乐状态 */
    int music_tab;          /* 0=全部, 1=收藏, 2=历史, 3=自建 */
    int music_genre_idx;
    int music_page_idx;
    char music_search[64];
    int cur_track_idx;
    int active_queue[MAX_PLAYLIST_ITEMS];
    int active_queue_len;
    int active_queue_pos;
    float vis_bars[WAVE_BANDS];
    float vis_peaks[WAVE_BANDS];
    LyricLine cur_lyrics[MAX_LYRIC_LINES];
    int cur_lyric_count;
    int sleep_timer_sec;    /* 0 = 关闭 */
    double sleep_elapsed_sec;

    /* 视频状态 */
    int cur_video_idx;
    uint32_t last_vid_seq;

    /* 特色1: 口味分析 */
    int taste_scroll;
    char taste_ai_text[1024];
    char taste_source_label[160];

    /* 特色2: 自然语言歌单 */
    char nl_query[256];
    GeneratedPlaylist nl_playlist;
    int nl_has_result;

    /* 特色3: 私人电台 */
    RadioState radio;
    int radio_show_reason;

    /* 特色4: 双人歌单 */
    DualBias dual_bias;
    GeneratedPlaylist dual_playlist;
    char dual_summary[256];

    /* 特色5: 音乐相册联动 */
    int mp_theme_idx;       /* 0..4 */
    char mp_nl_tweak[64];
    int mp_playing;
    int mp_photo_idx;
    double mp_slide_acc;
    GeneratedPlaylist mp_playlist;

    /* 特色6: 听歌报告 & AI DJ */
    int report_weekly;      /* 0=今日, 1=本周 */
    char report_ai_text[1024];
    char report_dj_text[320];
    char report_dj_src[64];
    char export_msg[160];

    /* Toast 提示 */
    char toast[160];
    double toast_ttl;

    int dirty;
    int quit_requested;
    char pending_ai_task[32];
} AppContext;

void ui_init(AppContext *ctx, const char *base_dir);
void ui_render(AppContext *ctx);
void ui_handle_touch(AppContext *ctx, int x, int y);
void ui_handle_text_line(AppContext *ctx, const char *line);
void ui_tick(AppContext *ctx, double dt_sec);

/* 供验收脚本直接渲染全部 12 页并保存 BMP */
int ui_self_render_all_pages(AppContext *ctx, const char *out_dir);

#endif /* UI_PAGES_H */

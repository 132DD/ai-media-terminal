#ifndef COMMON_H
#define COMMON_H

#include <stdint.h>
#include <stddef.h>
#include <time.h>
#include <pthread.h>

#define LCD_W 800
#define LCD_H 480

#define MAX_TRACKS 128
#define MAX_VIDEOS 32
#define MAX_PHOTOS 32
#define MAX_USERS 4
#define MAX_EVENTS 2048
#define MAX_PLAYLIST_ITEMS 64
#define MAX_CUSTOM_PLAYLISTS 16
#define MAX_LYRIC_LINES 128
#define WAVE_FPS 10
#define MAX_WAVE_SLICES 4096
#define WAVE_BANDS 8

typedef enum {
    PAGE_HOME = 0,
    PAGE_PHOTO,
    PAGE_MUSIC,
    PAGE_VIDEO,
    PAGE_AI_TASTE,
    PAGE_AI_PLAYLIST,
    PAGE_RADIO,
    PAGE_DUAL_USER,
    PAGE_MUSIC_PHOTO,
    PAGE_REPORT,
    PAGE_TEAM,
    PAGE_SETTINGS
} PageId;

typedef enum {
    MODE_SEQ = 0,
    MODE_SINGLE = 1,
    MODE_SHUFFLE = 2
} PlayMode;

typedef enum {
    END_NONE = 0,
    END_NATURAL = 1,
    END_SKIP_MANUAL = 2,
    END_STOP_EXIT = 3,
    END_ERROR = 4
} EndReason;

typedef enum {
    THEME_DARK = 0,
    THEME_LIGHT = 1
} ThemeMode;

typedef enum {
    AI_IDLE = 0,
    AI_LOADING = 1,
    AI_DONE_REAL = 2,
    AI_DONE_LOCAL_FALLBACK = 3,
    AI_ERROR = 4
} AiStatus;

typedef enum {
    RADIO_FAMILIAR = 0,
    RADIO_EXPLORE = 1,
    RADIO_SCENE = 2
} RadioMode;

typedef enum {
    DUAL_BIAS_A = 0,
    DUAL_BALANCED = 1,
    DUAL_BIAS_B = 2
} DualBias;

typedef struct {
    char id[16];
    char title[96];
    char artist[64];
    char genre[32];
    char mood[32];
    char scene[64];
    int vocal;          /* 0 = 纯器乐/少人声, 1 = 含人声 */
    int bpm;
    int duration_sec;   /* 0 = 未知 */
    char file_path[256];
    char lrc_path[256];
    char source[32];    /* "builtin_demo" or "user_local" */
} Track;

typedef struct {
    int time_ms;
    char text[128];
} LyricLine;

typedef struct {
    int valid;
    int fps;
    int slice_count;
    uint8_t energy[MAX_WAVE_SLICES];                /* 0..100 */
    uint8_t bands[MAX_WAVE_SLICES][WAVE_BANDS];     /* 0..100 */
} WaveformData;

typedef struct {
    char title[96];
    char file_path[256];
    int duration_sec;
} VideoItem;

typedef struct {
    char title[96];
    char theme[48];
    char file_path[256];
} PhotoItem;

typedef struct {
    char user_id[24];
    char track_id[16];
    int listened_sec;       /* 不计暂停时长 */
    int track_duration;
    int seeked_to_end;      /* 1 = 拖动到结尾，不算完整收听 */
    EndReason end_reason;
    int is_test_mode;       /* 1 = 测试操作，不计入正式偏好 */
    time_t timestamp;
} ListenEvent;

typedef struct {
    char name[48];
    char track_ids[MAX_PLAYLIST_ITEMS][16];
    int count;
} CustomPlaylist;

typedef struct {
    char id[24];
    char display_name[48];
    int is_demo;
    int onboarded;
    char fav_ids[MAX_TRACKS][16];
    int fav_count;
    char dislike_ids[MAX_TRACKS][16];
    int dislike_count;
    char pref_genres[8][32];
    int pref_genre_count;
    PlayMode play_mode;
    int volume;             /* 0..100 */
    ThemeMode theme;
    int slide_interval_sec; /* 2, 4, 6 */
    char last_track_id[16];
    int last_pos_sec;
    int is_test_mode;
    CustomPlaylist playlists[MAX_CUSTOM_PLAYLISTS];
    int playlist_count;
} UserProfile;

typedef struct {
    char top_genres[6][32];
    int top_genre_sec[6];
    int top_genre_pct[6];
    int genre_count;
    int top_track_idx[5];
    int top_track_sec[5];
    int top_track_plays[5];
    int top_track_count;
    int total_real_sec;
    int total_real_plays;
    int complete_plays;
    int skip_count;
    int today_sec;
    int today_plays;
    int week_sec;
    int week_plays;
    int sparse_data;        /* 1 = 数据较少，属初步分析 */
} UserStats;

typedef struct {
    char track_ids[MAX_PLAYLIST_ITEMS][16];
    char reasons[MAX_PLAYLIST_ITEMS][160];
    int count;
    int total_duration_sec;
    char title[96];
    char summary[512];
    char warning[256];
    char dj_intro[256];
    int is_ai_real;
    int cache_hit;
    char source_label[64];
} GeneratedPlaylist;

typedef struct {
    RadioMode mode;
    char scene_tag[32];
    float genre_bias[16];
    char genre_names[16][32];
    int genre_bias_count;
    int queue_indices[MAX_TRACKS];
    char queue_reasons[MAX_TRACKS][160];
    int queue_count;
    int queue_pos;
    char current_reason[256];
    int feedback_seq;
} RadioState;

typedef struct {
    int seq;
    AiStatus status;
    char task[32];
    char status_msg[160];
    char summary[1024];
    char warning[256];
    char dj_intro[320];
    char track_ids[MAX_PLAYLIST_ITEMS][16];
    char track_reasons[MAX_PLAYLIST_ITEMS][160];
    int track_count;
    time_t updated_at;
} AiResult;

typedef enum {
    ICON_NONE = 0,
    ICON_MUSIC,
    ICON_PHOTO,
    ICON_VIDEO,
    ICON_SPARKLE,
    ICON_RADIO,
    ICON_USERS,
    ICON_LINK,
    ICON_CHART,
    ICON_TEAM,
    ICON_SETTINGS,
    ICON_PLAY,
    ICON_PAUSE,
    ICON_PREV,
    ICON_NEXT,
    ICON_HEART,
    ICON_BACK,
    ICON_THEME,
    ICON_MINUS
} GfxIcon;

typedef struct {
    uint32_t bg;
    uint32_t bg_top;
    uint32_t bg_bot;
    uint32_t glow1;
    uint32_t glow2;
    uint32_t card;
    uint32_t card_bot;
    uint32_t card_alt;
    uint32_t border;
    uint32_t border_hi;
    uint32_t text;
    uint32_t text_dim;
    uint32_t text_muted;
    uint32_t accent;
    uint32_t accent_end;
    uint32_t accent2;
    uint32_t accent2_end;
    uint32_t ok;
    uint32_t warn;
    uint32_t danger;
    uint32_t topbar;
    uint32_t pill_bg;
} ThemePalette;

#endif /* COMMON_H */

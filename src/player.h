#ifndef PLAYER_H
#define PLAYER_H

#include "common.h"

#define VIDEO_STAGE_W 560
#define VIDEO_STAGE_H 316

typedef enum {
    MEDIA_NONE = 0,
    MEDIA_AUDIO = 1,
    MEDIA_VIDEO = 2
} MediaKind;

typedef struct {
    MediaKind kind;
    int is_playing;
    int is_paused;
    int volume;             /* 0..100 */
    float speed;            /* 0.5 .. 2.0 */
    int duration_sec;
    double pos_sec;         /* 估算当前播放位置 */
    double listened_sec;    /* 实际收听秒数（不含暂停） */
    int seeked_to_end;      /* 1 = 用户拖至结尾 */
    char current_id[16];
    char current_path[256];
} PlayerStatus;

int player_init(void);
void player_cleanup(void);
void player_set_session_context(const char *user_id, int test_mode);

/* 仅管理本项目 fork 出的 mplayer 子进程，不使用全局 killall */
int player_start_audio(const Track *track, int start_pos_sec, int volume);
int player_start_video(const VideoItem *video, int volume);

void player_toggle_pause(void);
void player_set_paused(int paused);
void player_set_volume(int vol);
void player_seek_rel(int delta_sec);
void player_seek_abs(int pos_sec);
void player_set_speed(float speed);

/* 主动停止（记录原因：END_SKIP_MANUAL 或 END_STOP_EXIT）并写入历史回调 */
void player_stop(EndReason reason, ListenEvent *out_event);

/* 周期性检查子进程状态与时间推进；若自然结束返回 1 并填充 out_event */
int player_tick(double dt_sec, ListenEvent *out_event);

PlayerStatus player_get_status(void);

/* 内嵌帧缓冲视频帧获取（无需弹出外部X11窗口） */
int player_has_new_video_frame(uint32_t last_seq);
int player_copy_video_frame(uint32_t *dst_rgb, int *out_w, int *out_h, uint32_t *io_last_seq);

/* 真实 PCM 音频能量/8频段可视化分析与异步缓存 */
int player_load_or_compute_waveform(const Track *track, const char *cache_dir, WaveformData *out_wf);
void player_request_waveform_async(const Track *track, const char *cache_dir);
int player_is_waveform_ready(const char *track_id);
int player_get_spectrum_at(const char *track_id, double pos_sec, uint8_t out_bands[WAVE_BANDS]);

#endif /* PLAYER_H */

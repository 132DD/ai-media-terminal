#include "player.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static pid_t g_child_pid = -1;
static int g_fifo_wr_fd = -1;
static char g_fifo_path[128] = {0};
static PlayerStatus g_st;
static char g_active_user_id[24] = "user_a";
static int g_active_test_mode = 0;

/* 内嵌帧缓冲视频解码线程与共享RGB帧 */
static char g_vpipe_path[128] = {0};
static pthread_t g_vid_thread;
static int g_vid_thread_started = 0;
static volatile int g_vid_running = 0;
static pthread_mutex_t g_vid_mtx = PTHREAD_MUTEX_INITIALIZER;
static uint32_t g_vid_rgb[VIDEO_STAGE_W * VIDEO_STAGE_H];
static int g_vid_w = 0;
static int g_vid_h = 0;
static uint32_t g_vid_seq = 0;

void player_set_session_context(const char *user_id, int test_mode)
{
    if (user_id) snprintf(g_active_user_id, sizeof(g_active_user_id), "%s", user_id);
    g_active_test_mode = test_mode;
}

static void send_slave_cmd(const char *cmd)
{
    if (g_fifo_wr_fd < 0 || !cmd) return;
    size_t len = strlen(cmd);
    ssize_t w = write(g_fifo_wr_fd, cmd, len);
    (void)w;
}

static int read_exact(int fd, uint8_t *buf, size_t n)
{
    size_t got = 0;
    while (got < n && g_vid_running) {
        ssize_t r = read(fd, buf + got, n - got);
        if (r > 0) {
            got += (size_t)r;
        } else if (r == 0) {
            return -1; /* EOF */
        } else {
            if (errno == EINTR) continue;
            return -1;
        }
    }
    return (got == n) ? 0 : -1;
}

static int read_line_fd(int fd, char *buf, size_t max_len)
{
    size_t i = 0;
    while (i + 1 < max_len && g_vid_running) {
        char ch = 0;
        ssize_t r = read(fd, &ch, 1);
        if (r == 1) {
            buf[i++] = ch;
            if (ch == '\n') break;
        } else if (r == 0) {
            return -1;
        } else {
            if (errno == EINTR) continue;
            return -1;
        }
    }
    buf[i] = '\0';
    return (i > 0) ? 0 : -1;
}

static uint8_t clamp_u8(int v)
{
    return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

static void *video_reader_thread(void *arg)
{
    (void)arg;
    int fd = open(g_vpipe_path, O_RDONLY);
    if (fd < 0) return NULL;

    char hdr[256];
    if (!g_vid_running || read_line_fd(fd, hdr, sizeof(hdr)) != 0 ||
        strncmp(hdr, "YUV4MPEG2", 9) != 0) {
        close(fd);
        return NULL;
    }

    int w = VIDEO_STAGE_W, h = VIDEO_STAGE_H;
    const char *pw = strstr(hdr, " W");
    const char *ph = strstr(hdr, " H");
    if (pw) w = atoi(pw + 2);
    if (ph) h = atoi(ph + 2);
    if (w <= 0 || h <= 0 || w > VIDEO_STAGE_W || h > VIDEO_STAGE_H) {
        close(fd);
        return NULL;
    }

    size_t y_sz = (size_t)w * (size_t)h;
    size_t uv_sz = (size_t)(w / 2) * (size_t)(h / 2);
    uint8_t *yuv = (uint8_t *)malloc(y_sz + uv_sz * 2);
    uint32_t *tmp_rgb = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!yuv || !tmp_rgb) {
        free(yuv);
        free(tmp_rgb);
        close(fd);
        return NULL;
    }

    while (g_vid_running) {
        char fhdr[128];
        if (read_line_fd(fd, fhdr, sizeof(fhdr)) != 0) break;
        if (strncmp(fhdr, "FRAME", 5) != 0) continue;
        if (read_exact(fd, yuv, y_sz + uv_sz * 2) != 0) break;

        const uint8_t *yp = yuv;
        const uint8_t *up = yuv + y_sz;
        const uint8_t *vp = up + uv_sz;
        int half_w = w / 2;

        for (int row = 0; row < h; row++) {
            const uint8_t *y_row = yp + row * w;
            const uint8_t *u_row = up + (row >> 1) * half_w;
            const uint8_t *v_row = vp + (row >> 1) * half_w;
            uint32_t *out_row = tmp_rgb + row * w;
            for (int col = 0; col < w; col++) {
                int yv = (int)y_row[col] - 16;
                int uv = (int)u_row[col >> 1] - 128;
                int vv = (int)v_row[col >> 1] - 128;
                int c298 = 298 * yv;
                uint8_t r = clamp_u8((c298 + 409 * vv + 128) >> 8);
                uint8_t g = clamp_u8((c298 - 100 * uv - 208 * vv + 128) >> 8);
                uint8_t b = clamp_u8((c298 + 516 * uv + 128) >> 8);
                out_row[col] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
            }
        }

        pthread_mutex_lock(&g_vid_mtx);
        g_vid_w = w;
        g_vid_h = h;
        memcpy(g_vid_rgb, tmp_rgb, (size_t)w * (size_t)h * sizeof(uint32_t));
        g_vid_seq++;
        pthread_mutex_unlock(&g_vid_mtx);
    }

    free(yuv);
    free(tmp_rgb);
    close(fd);
    return NULL;
}

static void stop_video_reader(void)
{
    g_vid_running = 0;
    if (g_vid_thread_started) {
        /* 若读线程仍在等待 open(O_RDONLY)，短暂以 O_WRONLY|O_NONBLOCK 触发其返回 */
        if (g_vpipe_path[0]) {
            int dummy = open(g_vpipe_path, O_WRONLY | O_NONBLOCK);
            if (dummy >= 0) close(dummy);
        }
        pthread_join(g_vid_thread, NULL);
        g_vid_thread_started = 0;
    }
    if (g_vpipe_path[0]) {
        unlink(g_vpipe_path);
        g_vpipe_path[0] = '\0';
    }
    pthread_mutex_lock(&g_vid_mtx);
    g_vid_w = 0;
    g_vid_h = 0;
    pthread_mutex_unlock(&g_vid_mtx);
}

static void terminate_child_only(void)
{
    g_vid_running = 0;
    if (g_fifo_wr_fd >= 0) {
        send_slave_cmd("quit\n");
        close(g_fifo_wr_fd);
        g_fifo_wr_fd = -1;
    }
    if (g_child_pid > 0) {
        int status = 0;
        int waited = 0;
        for (int i = 0; i < 6; i++) {
            pid_t p = waitpid(g_child_pid, &status, WNOHANG);
            if (p == g_child_pid || p < 0) {
                waited = 1;
                break;
            }
            struct timespec ts = {0, 25000000};
            nanosleep(&ts, NULL);
        }
        if (!waited) {
            kill(g_child_pid, SIGTERM);
            for (int i = 0; i < 6; i++) {
                pid_t p = waitpid(g_child_pid, &status, WNOHANG);
                if (p == g_child_pid || p < 0) {
                    waited = 1;
                    break;
                }
                struct timespec ts = {0, 25000000};
                nanosleep(&ts, NULL);
            }
        }
        if (!waited) {
            kill(g_child_pid, SIGKILL);
            waitpid(g_child_pid, &status, 0);
        }
        g_child_pid = -1;
    }
    stop_video_reader();
    if (g_fifo_path[0]) {
        unlink(g_fifo_path);
        g_fifo_path[0] = '\0';
    }
}

int player_init(void)
{
    memset(&g_st, 0, sizeof(g_st));
    g_st.volume = 75;
    g_st.speed = 1.0f;
    return 0;
}

void player_cleanup(void)
{
    terminate_child_only();
    g_st.is_playing = 0;
    g_st.is_paused = 0;
    g_st.kind = MEDIA_NONE;
}

static void build_listen_event(EndReason reason, ListenEvent *out_ev)
{
    if (!out_ev) return;
    memset(out_ev, 0, sizeof(*out_ev));
    if (g_st.kind != MEDIA_AUDIO || !g_st.current_id[0]) return;
    snprintf(out_ev->user_id, sizeof(out_ev->user_id), "%s", g_active_user_id);
    snprintf(out_ev->track_id, sizeof(out_ev->track_id), "%s", g_st.current_id);
    out_ev->listened_sec = (int)(g_st.listened_sec + 0.5);
    out_ev->track_duration = g_st.duration_sec;
    out_ev->seeked_to_end = g_st.seeked_to_end;
    out_ev->end_reason = reason;
    out_ev->is_test_mode = g_active_test_mode;
    out_ev->timestamp = time(NULL);
}

static int spawn_mplayer(const char *path, int is_video, int start_sec, int volume)
{
    if (!path || access(path, R_OK) != 0) {
        return -1;
    }
    terminate_child_only();

    snprintf(g_fifo_path, sizeof(g_fifo_path), "/tmp/ai_term_mplayer_%d.fifo", (int)getpid());
    unlink(g_fifo_path);
    if (mkfifo(g_fifo_path, 0600) != 0) {
        g_fifo_path[0] = '\0';
        return -1;
    }

    if (is_video) {
        snprintf(g_vpipe_path, sizeof(g_vpipe_path), "/tmp/ai_term_vpipe_%d.y4m", (int)getpid());
        unlink(g_vpipe_path);
        if (mkfifo(g_vpipe_path, 0600) != 0) {
            unlink(g_fifo_path);
            g_fifo_path[0] = '\0';
            g_vpipe_path[0] = '\0';
            return -1;
        }
        g_vid_running = 1;
        if (pthread_create(&g_vid_thread, NULL, video_reader_thread, NULL) == 0) {
            g_vid_thread_started = 1;
        } else {
            g_vid_running = 0;
            unlink(g_vpipe_path);
            g_vpipe_path[0] = '\0';
            unlink(g_fifo_path);
            g_fifo_path[0] = '\0';
            return -1;
        }
    }

    pid_t pid = fork();
    if (pid < 0) {
        terminate_child_only();
        return -1;
    }

    if (pid == 0) {
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > 2) close(devnull);
        }
        char input_arg[160], vol_arg[16], ss_arg[16], vo_arg[180];
        snprintf(input_arg, sizeof(input_arg), "file=%s", g_fifo_path);
        snprintf(vol_arg, sizeof(vol_arg), "%d", volume);
        snprintf(ss_arg, sizeof(ss_arg), "%d", start_sec > 0 ? start_sec : 0);

        if (is_video) {
            /* 使用 yuv4mpeg 管道流式解码，直接内嵌绘制到 800x480 虚拟屏内，不再另起外部窗口 */
            snprintf(vo_arg, sizeof(vo_arg), "yuv4mpeg:file=%s", g_vpipe_path);
            const char *argv[] = {
                "mplayer", "-slave", "-quiet", "-really-quiet",
                "-input", input_arg,
                "-volume", vol_arg,
                "-vo", vo_arg,
                "-vf", "scale=560:316",
                path, NULL
            };
            execvp("mplayer", (char *const *)argv);
        } else {
            const char *argv[] = {
                "mplayer", "-slave", "-quiet", "-really-quiet", "-novideo",
                "-input", input_arg,
                "-volume", vol_arg,
                "-ss", ss_arg,
                path, NULL
            };
            execvp("mplayer", (char *const *)argv);
        }
        _exit(127);
    }

    g_child_pid = pid;
    g_fifo_wr_fd = open(g_fifo_path, O_RDWR | O_NONBLOCK);
    return 0;
}

int player_start_audio(const Track *track, int start_pos_sec, int volume)
{
    if (!track || !track->file_path[0]) return -1;
    if (volume < 0) volume = 0;
    if (volume > 100) volume = 100;
    if (start_pos_sec < 0 || (track->duration_sec > 0 && start_pos_sec >= track->duration_sec - 1)) {
        start_pos_sec = 0;
    }

    if (spawn_mplayer(track->file_path, 0, start_pos_sec, volume) != 0) {
        g_st.is_playing = 0;
        g_st.kind = MEDIA_NONE;
        return -1;
    }
    g_st.kind = MEDIA_AUDIO;
    g_st.is_playing = 1;
    g_st.is_paused = 0;
    g_st.volume = volume;
    g_st.speed = 1.0f;
    g_st.duration_sec = track->duration_sec;
    g_st.pos_sec = (double)start_pos_sec;
    g_st.listened_sec = 0.0;
    g_st.seeked_to_end = 0;
    snprintf(g_st.current_id, sizeof(g_st.current_id), "%s", track->id);
    snprintf(g_st.current_path, sizeof(g_st.current_path), "%s", track->file_path);
    return 0;
}

int player_start_video(const VideoItem *video, int volume)
{
    if (!video || !video->file_path[0]) return -1;
    if (volume < 0) volume = 0;
    if (volume > 100) volume = 100;

    if (spawn_mplayer(video->file_path, 1, 0, volume) != 0) {
        g_st.is_playing = 0;
        g_st.kind = MEDIA_NONE;
        return -1;
    }
    g_st.kind = MEDIA_VIDEO;
    g_st.is_playing = 1;
    g_st.is_paused = 0;
    g_st.volume = volume;
    g_st.speed = 1.0f;
    g_st.duration_sec = video->duration_sec;
    g_st.pos_sec = 0.0;
    g_st.listened_sec = 0.0;
    g_st.seeked_to_end = 0;
    g_st.current_id[0] = '\0';
    snprintf(g_st.current_path, sizeof(g_st.current_path), "%s", video->file_path);
    return 0;
}

void player_toggle_pause(void)
{
    if (!g_st.is_playing) return;
    g_st.is_paused = !g_st.is_paused;
    send_slave_cmd("pause\n");
}

void player_set_paused(int paused)
{
    if (!g_st.is_playing) return;
    if (g_st.is_paused != (paused ? 1 : 0)) {
        g_st.is_paused = paused ? 1 : 0;
        send_slave_cmd("pause\n");
    }
}

void player_set_volume(int vol)
{
    if (vol < 0) vol = 0;
    if (vol > 100) vol = 100;
    g_st.volume = vol;
    if (g_st.is_playing) {
        char cmd[48];
        if (g_st.is_paused) {
            snprintf(cmd, sizeof(cmd), "pausing_keep volume %d 1\n", vol);
        } else {
            snprintf(cmd, sizeof(cmd), "volume %d 1\n", vol);
        }
        send_slave_cmd(cmd);
    }
}

void player_seek_rel(int delta_sec)
{
    if (!g_st.is_playing) return;
    double old_pos = g_st.pos_sec;
    double new_pos = old_pos + (double)delta_sec;
    if (new_pos < 0.0) new_pos = 0.0;
    if (g_st.duration_sec > 0 && new_pos > (double)g_st.duration_sec) {
        new_pos = (double)g_st.duration_sec;
    }
    if (g_st.duration_sec > 0 && new_pos >= (double)g_st.duration_sec * 0.85 && delta_sec > 0) {
        g_st.seeked_to_end = 1;
    }
    g_st.pos_sec = new_pos;

    char cmd[48];
    snprintf(cmd, sizeof(cmd), "seek %d 0\n", delta_sec);
    send_slave_cmd(cmd);
    if (g_st.is_paused) g_st.is_paused = 0;
}

void player_seek_abs(int pos_sec)
{
    if (!g_st.is_playing) return;
    if (pos_sec < 0) pos_sec = 0;
    if (g_st.duration_sec > 0 && pos_sec > g_st.duration_sec) pos_sec = g_st.duration_sec;
    if (g_st.duration_sec > 0 && (double)pos_sec >= (double)g_st.duration_sec * 0.85 &&
        (double)pos_sec - g_st.pos_sec > 3.0) {
        g_st.seeked_to_end = 1;
    }
    g_st.pos_sec = (double)pos_sec;
    char cmd[48];
    snprintf(cmd, sizeof(cmd), "seek %d 2\n", pos_sec);
    send_slave_cmd(cmd);
    if (g_st.is_paused) g_st.is_paused = 0;
}

void player_set_speed(float speed)
{
    if (speed < 0.5f) speed = 0.5f;
    if (speed > 2.0f) speed = 2.0f;
    g_st.speed = speed;
    if (g_st.is_playing) {
        char cmd[48];
        snprintf(cmd, sizeof(cmd), "speed_set %.2f\n", speed);
        send_slave_cmd(cmd);
        if (g_st.is_paused) g_st.is_paused = 0;
    }
}

void player_stop(EndReason reason, ListenEvent *out_event)
{
    if (g_st.is_playing) {
        build_listen_event(reason, out_event);
    } else if (out_event) {
        memset(out_event, 0, sizeof(*out_event));
    }
    terminate_child_only();
    g_st.is_playing = 0;
    g_st.is_paused = 0;
    g_st.kind = MEDIA_NONE;
}

int player_tick(double dt_sec, ListenEvent *out_event)
{
    if (out_event) memset(out_event, 0, sizeof(*out_event));
    if (!g_st.is_playing || g_child_pid <= 0) return 0;

    if (!g_st.is_paused && dt_sec > 0.0) {
        g_st.pos_sec += dt_sec * (double)g_st.speed;
        g_st.listened_sec += dt_sec;
        if (g_st.duration_sec > 0 && g_st.pos_sec > (double)g_st.duration_sec) {
            g_st.pos_sec = (double)g_st.duration_sec;
        }
    }

    int status = 0;
    pid_t p = waitpid(g_child_pid, &status, WNOHANG);
    if (p == g_child_pid) {
        g_child_pid = -1;
        if (g_fifo_wr_fd >= 0) {
            close(g_fifo_wr_fd);
            g_fifo_wr_fd = -1;
        }
        stop_video_reader();
        if (g_fifo_path[0]) {
            unlink(g_fifo_path);
            g_fifo_path[0] = '\0';
        }
        EndReason r = END_NATURAL;
        if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
            r = END_ERROR;
        }
        build_listen_event(r, out_event);
        g_st.is_playing = 0;
        g_st.is_paused = 0;
        g_st.kind = MEDIA_NONE;
        return 1;
    }
    return 0;
}

PlayerStatus player_get_status(void)
{
    return g_st;
}

int player_has_new_video_frame(uint32_t last_seq)
{
    pthread_mutex_lock(&g_vid_mtx);
    int has = (g_vid_w > 0 && g_vid_h > 0 && g_vid_seq != last_seq);
    pthread_mutex_unlock(&g_vid_mtx);
    return has;
}

int player_copy_video_frame(uint32_t *dst_rgb, int *out_w, int *out_h, uint32_t *io_last_seq)
{
    if (!dst_rgb) return 0;
    pthread_mutex_lock(&g_vid_mtx);
    int ok = (g_vid_w > 0 && g_vid_h > 0);
    if (ok) {
        memcpy(dst_rgb, g_vid_rgb, (size_t)g_vid_w * (size_t)g_vid_h * sizeof(uint32_t));
        if (out_w) *out_w = g_vid_w;
        if (out_h) *out_h = g_vid_h;
        if (io_last_seq) *io_last_seq = g_vid_seq;
    }
    pthread_mutex_unlock(&g_vid_mtx);
    return ok;
}

/* 比较 double 用于计算 96 百分位频段参考峰值 */
static int cmp_double_asc(const void *a, const void *b)
{
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

/* 解析 WAV 文件头的采样率与 PCM 数据，按 WAVE_FPS(10Hz) 计算 Hann 窗 Goertzel 8 频段能量 */
static int compute_wav_waveform(const char *wav_path, WaveformData *wf)
{
    FILE *fp = fopen(wav_path, "rb");
    if (!fp) return -1;

    uint8_t riff[12];
    if (fread(riff, 1, 12, fp) != 12 || memcmp(riff, "RIFF", 4) != 0 || memcmp(riff + 8, "WAVE", 4) != 0) {
        fclose(fp);
        return -1;
    }

    uint16_t channels = 1, bits = 16;
    uint32_t sr = 16000;
    long data_offset = -1;
    uint32_t data_size = 0;

    while (!feof(fp)) {
        uint8_t chdr[8];
        if (fread(chdr, 1, 8, fp) != 8) break;
        uint32_t csize = (uint32_t)chdr[4] | ((uint32_t)chdr[5] << 8) |
                         ((uint32_t)chdr[6] << 16) | ((uint32_t)chdr[7] << 24);
        if (memcmp(chdr, "fmt ", 4) == 0 && csize >= 16) {
            uint8_t fmt[16];
            if (fread(fmt, 1, 16, fp) != 16) break;
            channels = (uint16_t)fmt[2] | ((uint16_t)fmt[3] << 8);
            sr = (uint32_t)fmt[4] | ((uint32_t)fmt[5] << 8) |
                 ((uint32_t)fmt[6] << 16) | ((uint32_t)fmt[7] << 24);
            bits = (uint16_t)fmt[14] | ((uint16_t)fmt[15] << 8);
            if (csize > 16) fseek(fp, (long)(csize - 16), SEEK_CUR);
        } else if (memcmp(chdr, "data", 4) == 0) {
            data_offset = ftell(fp);
            data_size = csize;
            break;
        } else {
            fseek(fp, (long)(csize + (csize & 1U)), SEEK_CUR);
        }
    }

    if (data_offset < 0 || data_size == 0 || bits != 16 || channels == 0 || sr == 0) {
        fclose(fp);
        return -1;
    }

    uint32_t total_frames = data_size / (2U * channels);
    if (total_frames < 64) {
        fclose(fp);
        return -1;
    }

    double duration_sec = (double)total_frames / (double)sr;
    int slice_count = (int)ceil(duration_sec * (double)WAVE_FPS);
    if (slice_count < 20) slice_count = 20;
    if (slice_count > MAX_WAVE_SLICES) slice_count = MAX_WAVE_SLICES;

    double *slice_raw_e = (double *)calloc((size_t)slice_count, sizeof(double));
    double (*slice_raw_b)[WAVE_BANDS] = (double (*)[WAVE_BANDS])calloc((size_t)slice_count, sizeof(double[WAVE_BANDS]));
    double *sort_tmp = (double *)calloc((size_t)slice_count, sizeof(double));
    if (!slice_raw_e || !slice_raw_b || !sort_tmp) {
        free(slice_raw_e);
        free(slice_raw_b);
        free(sort_tmp);
        fclose(fp);
        return -1;
    }

    static const double band_freqs[WAVE_BANDS] = {65.0, 130.0, 260.0, 520.0, 1000.0, 2000.0, 4000.0, 7200.0};
    double cos_coeff[WAVE_BANDS];
    int band_active[WAVE_BANDS];
    for (int b = 0; b < WAVE_BANDS; b++) {
        if (band_freqs[b] < 0.48 * (double)sr) {
            double omega = 2.0 * M_PI * band_freqs[b] / (double)sr;
            cos_coeff[b] = 2.0 * cos(omega);
            band_active[b] = 1;
        } else {
            cos_coeff[b] = 0.0;
            band_active[b] = 0;
        }
    }

    double hann[1024];
    for (int i = 0; i < 1024; i++) {
        hann[i] = 0.5 * (1.0 - cos((2.0 * M_PI * (double)i) / 1023.0));
    }

    double hop_frames = (double)total_frames / (double)slice_count;
    int16_t buf[1024 * 8];
    uint16_t read_ch = channels > 8 ? 8 : channels;
    double max_e = 1e-6;

    for (int s = 0; s < slice_count; s++) {
        long frame_pos = (long)((double)s * hop_frames);
        if (frame_pos >= (long)total_frames) frame_pos = (long)total_frames - 1;
        long fstart = data_offset + frame_pos * 2L * (long)channels;
        fseek(fp, fstart, SEEK_SET);

        uint32_t remain = total_frames - (uint32_t)frame_pos;
        uint32_t sample_win = remain > 1024U ? 1024U : remain;
        size_t need = (size_t)sample_win * channels;
        if (need > sizeof(buf) / sizeof(buf[0])) {
            sample_win = (uint32_t)((sizeof(buf) / sizeof(buf[0])) / channels);
            need = (size_t)sample_win * channels;
        }
        size_t got = fread(buf, sizeof(int16_t), need, fp);
        uint32_t n = (uint32_t)(got / channels);
        if (n == 0) continue;

        double mono[1024];
        double sum_sq = 0.0;
        for (uint32_t i = 0; i < n; i++) {
            double v = 0.0;
            for (uint16_t c = 0; c < read_ch; c++) {
                v += (double)buf[i * channels + c] / 32768.0;
            }
            v /= (double)read_ch;
            sum_sq += v * v;
            mono[i] = v * (n == 1024U ? hann[i] : (0.5 * (1.0 - cos(2.0 * M_PI * (double)i / (double)(n > 1 ? n - 1 : 1)))));
        }
        double rms = sqrt(sum_sq / (double)n);
        slice_raw_e[s] = rms;
        if (rms > max_e) max_e = rms;

        for (int b = 0; b < WAVE_BANDS; b++) {
            if (!band_active[b]) {
                slice_raw_b[s][b] = 0.0;
                continue;
            }
            double coeff = cos_coeff[b];
            double q0 = 0.0, q1 = 0.0, q2 = 0.0;
            for (uint32_t i = 0; i < n; i++) {
                q0 = coeff * q1 - q2 + mono[i];
                q2 = q1;
                q1 = q0;
            }
            double power = q1 * q1 + q2 * q2 - q1 * q2 * coeff;
            if (power < 0.0) power = 0.0;
            slice_raw_b[s][b] = sqrt(power) / (double)n;
        }
    }
    fclose(fp);

    /* 各频段独立按 96 百分位与全局地板归一化，确保高频不过暗、低频不溢出 */
    double band_ref[WAVE_BANDS];
    for (int b = 0; b < WAVE_BANDS; b++) {
        for (int s = 0; s < slice_count; s++) sort_tmp[s] = slice_raw_b[s][b];
        qsort(sort_tmp, (size_t)slice_count, sizeof(double), cmp_double_asc);
        int p96_idx = (int)((double)(slice_count - 1) * 0.96);
        double ref = sort_tmp[p96_idx];
        if (ref < 0.0025) ref = 0.0025;
        band_ref[b] = ref;
    }

    memset(wf, 0, sizeof(*wf));
    wf->valid = 1;
    wf->fps = WAVE_FPS;
    wf->slice_count = slice_count;
    for (int s = 0; s < slice_count; s++) {
        int ev = (int)((slice_raw_e[s] / max_e) * 100.0);
        if (ev < 5 && slice_raw_e[s] > 0.001) ev = 5;
        if (ev > 100) ev = 100;
        wf->energy[s] = (uint8_t)ev;
        for (int b = 0; b < WAVE_BANDS; b++) {
            double norm = slice_raw_b[s][b] / band_ref[b];
            if (norm > 1.0) norm = 1.0;
            int bv = (int)(pow(norm, 0.52) * 100.0);
            if (bv < 4 && slice_raw_b[s][b] > 0.0003) bv = 4;
            if (bv > 100) bv = 100;
            wf->bands[s][b] = (uint8_t)bv;
        }
    }

    free(slice_raw_e);
    free(slice_raw_b);
    free(sort_tmp);
    return 0;
}

static int read_wf_cache_file(const char *cache_path, WaveformData *out_wf)
{
    FILE *cf = fopen(cache_path, "rb");
    if (!cf) return -1;
    char magic[4];
    int32_t fps = 0, sc = 0;
    if (fread(magic, 1, 4, cf) != 4 || memcmp(magic, "WFV2", 4) != 0 ||
        fread(&fps, sizeof(int32_t), 1, cf) != 1 ||
        fread(&sc, sizeof(int32_t), 1, cf) != 1 ||
        fps <= 0 || sc <= 0 || sc > MAX_WAVE_SLICES) {
        fclose(cf);
        return -1;
    }
    memset(out_wf, 0, sizeof(*out_wf));
    if (fread(out_wf->energy, 1, (size_t)sc, cf) != (size_t)sc ||
        fread(out_wf->bands, WAVE_BANDS, (size_t)sc, cf) != (size_t)sc) {
        fclose(cf);
        memset(out_wf, 0, sizeof(*out_wf));
        return -1;
    }
    fclose(cf);
    out_wf->valid = 1;
    out_wf->fps = fps;
    out_wf->slice_count = sc;
    return 0;
}

static int write_wf_cache_file(const char *cache_path, const WaveformData *wf)
{
    if (!wf || !wf->valid || wf->slice_count <= 0 || wf->slice_count > MAX_WAVE_SLICES) return -1;
    char tmp_path[320];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp_%lu", cache_path, (unsigned long)pthread_self());
    FILE *cf = fopen(tmp_path, "wb");
    if (!cf) return -1;
    const char magic[4] = {'W', 'F', 'V', '2'};
    int32_t fps = (int32_t)wf->fps;
    int32_t sc = (int32_t)wf->slice_count;
    int ok = (fwrite(magic, 1, 4, cf) == 4 &&
              fwrite(&fps, sizeof(int32_t), 1, cf) == 1 &&
              fwrite(&sc, sizeof(int32_t), 1, cf) == 1 &&
              fwrite(wf->energy, 1, (size_t)sc, cf) == (size_t)sc &&
              fwrite(wf->bands, WAVE_BANDS, (size_t)sc, cf) == (size_t)sc);
    fclose(cf);
    if (!ok) {
        unlink(tmp_path);
        return -1;
    }
    rename(tmp_path, cache_path);
    return 0;
}

static int compute_track_waveform_uncached(const Track *track, WaveformData *out_wf)
{
    if (!track || !out_wf) return -1;
    int rc = -1;
    size_t plen = strlen(track->file_path);
    if (plen > 4 && strcasecmp(track->file_path + plen - 4, ".wav") == 0) {
        rc = compute_wav_waveform(track->file_path, out_wf);
    } else {
        /* 对于 mp3/flac 使用 -ao pcm:fast 快速离线解码计算真实 PCM 频谱 */
        char tmp_wav[256];
        snprintf(tmp_wav, sizeof(tmp_wav), "/tmp/ai_term_wf_%d_%lu.wav",
                 (int)getpid(), (unsigned long)pthread_self());
        unlink(tmp_wav);
        pid_t pid = fork();
        if (pid == 0) {
            int dn = open("/dev/null", O_RDWR);
            if (dn >= 0) { dup2(dn, 0); dup2(dn, 1); dup2(dn, 2); if (dn > 2) close(dn); }
            char ao_arg[300];
            snprintf(ao_arg, sizeof(ao_arg), "pcm:fast:file=%s", tmp_wav);
            const char *argv[] = {"mplayer", "-really-quiet", "-vc", "null", "-vo", "null", "-ao", ao_arg, track->file_path, NULL};
            execvp("mplayer", (char *const *)argv);
            _exit(127);
        } else if (pid > 0) {
            int st = 0;
            waitpid(pid, &st, 0);
            rc = compute_wav_waveform(tmp_wav, out_wf);
            unlink(tmp_wav);
        }
    }
    return rc;
}

int player_load_or_compute_waveform(const Track *track, const char *cache_dir, WaveformData *out_wf)
{
    if (!track || !out_wf) return -1;
    memset(out_wf, 0, sizeof(*out_wf));

    char cache_path[300];
    snprintf(cache_path, sizeof(cache_path), "%s/%s.wf", cache_dir, track->id);
    if (read_wf_cache_file(cache_path, out_wf) == 0) {
        return 0;
    }

    int rc = compute_track_waveform_uncached(track, out_wf);
    if (rc == 0) {
        write_wf_cache_file(cache_path, out_wf);
    }
    return rc;
}

static pthread_mutex_t g_wf_mtx = PTHREAD_MUTEX_INITIALIZER;
static WaveformData g_wf_cache;
static char g_wf_ready_id[32] = {0};
static char g_wf_req_id[32] = {0};

typedef struct {
    Track track;
    char cache_dir[300];
} WaveformTask;

static void *waveform_worker(void *arg)
{
    WaveformTask *task = (WaveformTask *)arg;
    WaveformData *wf = (WaveformData *)calloc(1, sizeof(WaveformData));
    if (wf && player_load_or_compute_waveform(&task->track, task->cache_dir, wf) == 0) {
        pthread_mutex_lock(&g_wf_mtx);
        if (strcmp(g_wf_req_id, task->track.id) == 0) {
            g_wf_cache = *wf;
            snprintf(g_wf_ready_id, sizeof(g_wf_ready_id), "%s", task->track.id);
        }
        pthread_mutex_unlock(&g_wf_mtx);
    }
    free(wf);
    free(task);
    return NULL;
}

void player_request_waveform_async(const Track *track, const char *cache_dir)
{
    if (!track || !cache_dir) return;

    pthread_mutex_lock(&g_wf_mtx);
    int already_ready = (g_wf_cache.valid && strcmp(g_wf_ready_id, track->id) == 0);
    int already_loading = (strcmp(g_wf_req_id, track->id) == 0);
    if (already_ready) {
        pthread_mutex_unlock(&g_wf_mtx);
        return;
    }
    snprintf(g_wf_req_id, sizeof(g_wf_req_id), "%s", track->id);
    if (already_loading && !g_wf_cache.valid) {
        pthread_mutex_unlock(&g_wf_mtx);
        return;
    }
    g_wf_cache.valid = 0;
    g_wf_ready_id[0] = '\0';
    pthread_mutex_unlock(&g_wf_mtx);

    /* Fast path: WFV2 磁盘缓存命中时直接 0.2ms 加载 */
    char cache_path[300];
    snprintf(cache_path, sizeof(cache_path), "%s/%s.wf", cache_dir, track->id);
    WaveformData *disk_wf = (WaveformData *)calloc(1, sizeof(WaveformData));
    if (disk_wf && read_wf_cache_file(cache_path, disk_wf) == 0) {
        pthread_mutex_lock(&g_wf_mtx);
        if (strcmp(g_wf_req_id, track->id) == 0) {
            g_wf_cache = *disk_wf;
            snprintf(g_wf_ready_id, sizeof(g_wf_ready_id), "%s", track->id);
        }
        pthread_mutex_unlock(&g_wf_mtx);
        free(disk_wf);
        return;
    }
    free(disk_wf);

    /* Cache miss: 后台线程异步解码计算，绝不阻塞播放与主循环 */
    WaveformTask *task = (WaveformTask *)calloc(1, sizeof(WaveformTask));
    if (!task) return;
    task->track = *track;
    snprintf(task->cache_dir, sizeof(task->cache_dir), "%s", cache_dir);

    pthread_t th;
    if (pthread_create(&th, NULL, waveform_worker, task) == 0) {
        pthread_detach(th);
    } else {
        free(task);
    }
}

int player_is_waveform_ready(const char *track_id)
{
    if (!track_id) return 0;
    pthread_mutex_lock(&g_wf_mtx);
    int ok = (g_wf_cache.valid && strcmp(g_wf_ready_id, track_id) == 0);
    pthread_mutex_unlock(&g_wf_mtx);
    return ok;
}

int player_get_spectrum_at(const char *track_id, double pos_sec, uint8_t out_bands[WAVE_BANDS])
{
    if (!track_id || !out_bands) return 0;
    memset(out_bands, 0, WAVE_BANDS);

    pthread_mutex_lock(&g_wf_mtx);
    if (!g_wf_cache.valid || strcmp(g_wf_ready_id, track_id) != 0 ||
        g_wf_cache.slice_count <= 0 || g_wf_cache.fps <= 0) {
        pthread_mutex_unlock(&g_wf_mtx);
        return 0;
    }

    if (pos_sec < 0.0) pos_sec = 0.0;
    double fidx = pos_sec * (double)g_wf_cache.fps;
    double max_idx = (double)(g_wf_cache.slice_count - 1);
    if (fidx > max_idx) fidx = max_idx;

    int i0 = (int)floor(fidx);
    int i1 = i0 + 1;
    if (i1 >= g_wf_cache.slice_count) i1 = g_wf_cache.slice_count - 1;
    double frac = fidx - (double)i0;

    for (int b = 0; b < WAVE_BANDS; b++) {
        double v0 = (double)g_wf_cache.bands[i0][b];
        double v1 = (double)g_wf_cache.bands[i1][b];
        int iv = (int)(v0 * (1.0 - frac) + v1 * frac + 0.5);
        if (iv < 0) iv = 0;
        if (iv > 100) iv = 100;
        out_bands[b] = (uint8_t)iv;
    }
    pthread_mutex_unlock(&g_wf_mtx);
    return 1;
}

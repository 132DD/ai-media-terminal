#include "input.h"
#include "common.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define EVT_QUEUE_CAP 64
#define CMD_FIFO_PATH "/tmp/ai_term_cmd.fifo"

static int g_ts_fd = -1;
static int g_fifo_fd = -1;
static int g_headless = 0;
static volatile int g_running = 0;
static pthread_t g_thread;
static int g_thread_started = 0;

static pthread_mutex_t g_q_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_q_cond = PTHREAD_COND_INITIALIZER;
static InputEvent g_queue[EVT_QUEUE_CAP];
static int g_q_head = 0, g_q_tail = 0, g_q_count = 0;

static uint64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}

static void push_event(const InputEvent *ev)
{
    pthread_mutex_lock(&g_q_mutex);
    if (g_q_count < EVT_QUEUE_CAP) {
        g_queue[g_q_tail] = *ev;
        g_q_tail = (g_q_tail + 1) % EVT_QUEUE_CAP;
        g_q_count++;
        pthread_cond_signal(&g_q_cond);
    }
    pthread_mutex_unlock(&g_q_mutex);
}

static void *input_thread_fn(void *arg)
{
    (void)arg;
    int abs_x = -1, abs_y = -1;
    int last_x = -1, last_y = -1;
    int touch_down = 0;
    int axis_dirty = 0;
    uint64_t last_touch_ms = 0;
    char stdin_buf[256];
    int stdin_len = 0;
    char fifo_buf[256];
    int fifo_len = 0;
    int stdin_eof = 0;

    while (g_running) {
        struct pollfd fds[3];
        int nfds = 0;
        int idx_ts = -1, idx_in = -1, idx_fifo = -1;

        if (g_ts_fd >= 0) {
            idx_ts = nfds;
            fds[nfds].fd = g_ts_fd;
            fds[nfds].events = POLLIN;
            fds[nfds].revents = 0;
            nfds++;
        }
        if (!stdin_eof && isatty(STDIN_FILENO)) {
            idx_in = nfds;
            fds[nfds].fd = STDIN_FILENO;
            fds[nfds].events = POLLIN;
            fds[nfds].revents = 0;
            nfds++;
        }
        if (g_fifo_fd >= 0) {
            idx_fifo = nfds;
            fds[nfds].fd = g_fifo_fd;
            fds[nfds].events = POLLIN;
            fds[nfds].revents = 0;
            nfds++;
        }

        if (nfds == 0) {
            struct timespec req = {0, 50000000};
            nanosleep(&req, NULL);
            continue;
        }

        int rc = poll(fds, (nfds_t)nfds, 100);
        if (rc <= 0) continue;

        /* 1. 触摸屏事件 (/dev/ubuntu_event) */
        if (idx_ts >= 0 && (fds[idx_ts].revents & POLLIN)) {
            struct input_event ie;
            ssize_t r;
            while ((r = read(g_ts_fd, &ie, sizeof(ie))) == (ssize_t)sizeof(ie)) {
                if (ie.type == EV_KEY && ie.code == BTN_TOUCH) {
                    touch_down = (ie.value != 0) ? 1 : 0;
                    if (!touch_down) axis_dirty = 0;
                } else if (ie.type == EV_ABS && ie.code == ABS_X) {
                    abs_x = ie.value;
                    last_x = ie.value;
                    axis_dirty = 1;
                } else if (ie.type == EV_ABS && ie.code == ABS_Y) {
                    abs_y = ie.value;
                    last_y = ie.value;
                    axis_dirty = 1;
                }

                if (touch_down && ie.type == EV_SYN && axis_dirty && last_x >= 0 && last_y >= 0) {
                    uint64_t t = now_ms();
                    if (t - last_touch_ms >= 35) {
                        int cx = last_x < 0 ? 0 : (last_x >= LCD_W ? LCD_W - 1 : last_x);
                        int cy = last_y < 0 ? 0 : (last_y >= LCD_H ? LCD_H - 1 : last_y);
                        InputEvent ev;
                        memset(&ev, 0, sizeof(ev));
                        ev.type = EVT_TOUCH;
                        ev.x = cx;
                        ev.y = cy;
                        push_event(&ev);
                        last_touch_ms = t;
                    }
                    axis_dirty = 0;
                    abs_x = -1;
                    abs_y = -1;
                } else if (!touch_down) {
                    /* 当横纵坐标配对完成，或收到 EV_SYN / BTN_TOUCH 释放时判定一次有效点击 */
                    int ready = (abs_x >= 0 && abs_y >= 0) &&
                                ((ie.type == EV_ABS && (ie.code == ABS_X || ie.code == ABS_Y)) ||
                                 (ie.type == EV_SYN) ||
                                 (ie.type == EV_KEY && ie.code == BTN_TOUCH && ie.value == 0));
                    if (ready) {
                        int cx = abs_x < 0 ? 0 : (abs_x >= LCD_W ? LCD_W - 1 : abs_x);
                        int cy = abs_y < 0 ? 0 : (abs_y >= LCD_H ? LCD_H - 1 : abs_y);
                        int in_slider = (cx >= 430 && cx <= 776 && cy >= 290 && cy <= 430);
                        uint64_t min_gap = in_slider ? 45ULL : 130ULL;
                        uint64_t t = now_ms();
                        if (t - last_touch_ms >= min_gap) {
                            InputEvent ev;
                            memset(&ev, 0, sizeof(ev));
                            ev.type = EVT_TOUCH;
                            ev.x = cx;
                            ev.y = cy;
                            push_event(&ev);
                            last_touch_ms = t;
                        }
                        abs_x = -1;
                        abs_y = -1;
                        axis_dirty = 0;
                    }
                }
            }
        }

        /* 2. 终端键盘自然语言输入 */
        if (idx_in >= 0 && (fds[idx_in].revents & POLLIN)) {
            char ch;
            ssize_t r = read(STDIN_FILENO, &ch, 1);
            if (r == 0) {
                stdin_eof = 1;
            } else if (r == 1) {
                if (ch == '\n' || ch == '\r') {
                    stdin_buf[stdin_len] = '\0';
                    if (stdin_len > 0) {
                        InputEvent ev;
                        memset(&ev, 0, sizeof(ev));
                        if (strcmp(stdin_buf, ":quit") == 0 || strcmp(stdin_buf, "exit") == 0) {
                            ev.type = EVT_QUIT;
                        } else {
                            ev.type = EVT_TEXT_LINE;
                            snprintf(ev.text, sizeof(ev.text), "%s", stdin_buf);
                        }
                        push_event(&ev);
                        stdin_len = 0;
                    }
                } else if (stdin_len < (int)sizeof(stdin_buf) - 1) {
                    stdin_buf[stdin_len++] = ch;
                }
            }
        }

        /* 3. 控制管道输入 (用于外部脚本或中文输入助手) */
        if (idx_fifo >= 0 && (fds[idx_fifo].revents & POLLIN)) {
            char ch;
            while (read(g_fifo_fd, &ch, 1) == 1) {
                if (ch == '\n' || ch == '\r') {
                    fifo_buf[fifo_len] = '\0';
                    if (fifo_len > 0) {
                        InputEvent ev;
                        memset(&ev, 0, sizeof(ev));
                        if (strncmp(fifo_buf, "TOUCH ", 6) == 0) {
                            int tx = 0, ty = 0;
                            if (sscanf(fifo_buf + 6, "%d %d", &tx, &ty) == 2) {
                                ev.type = EVT_TOUCH;
                                ev.x = tx;
                                ev.y = ty;
                                push_event(&ev);
                            }
                        } else if (strcmp(fifo_buf, "QUIT") == 0) {
                            ev.type = EVT_QUIT;
                            push_event(&ev);
                        } else {
                            ev.type = EVT_TEXT_LINE;
                            snprintf(ev.text, sizeof(ev.text), "%s", fifo_buf);
                            push_event(&ev);
                        }
                        fifo_len = 0;
                    }
                } else if (fifo_len < (int)sizeof(fifo_buf) - 1) {
                    fifo_buf[fifo_len++] = ch;
                }
            }
        }
    }
    return NULL;
}

int input_init(int headless)
{
    g_headless = headless;
    if (!headless) {
        g_ts_fd = open("/dev/ubuntu_event", O_RDONLY | O_NONBLOCK);
        if (g_ts_fd < 0) {
            perror("[input] warning: /dev/ubuntu_event not opened");
        }
    }

    unlink(CMD_FIFO_PATH);
    if (mkfifo(CMD_FIFO_PATH, 0666) == 0 || errno == EEXIST) {
        g_fifo_fd = open(CMD_FIFO_PATH, O_RDWR | O_NONBLOCK);
    }

    g_running = 1;
    if (pthread_create(&g_thread, NULL, input_thread_fn, NULL) == 0) {
        g_thread_started = 1;
    } else {
        g_running = 0;
        return -1;
    }
    return 0;
}

void input_cleanup(void)
{
    g_running = 0;
    if (g_thread_started) {
        pthread_join(g_thread, NULL);
        g_thread_started = 0;
    }
    if (g_ts_fd >= 0) {
        close(g_ts_fd);
        g_ts_fd = -1;
    }
    if (g_fifo_fd >= 0) {
        close(g_fifo_fd);
        g_fifo_fd = -1;
    }
    unlink(CMD_FIFO_PATH);
}

int input_poll_event(InputEvent *out_ev, int timeout_ms)
{
    if (!out_ev) return 0;
    pthread_mutex_lock(&g_q_mutex);
    if (g_q_count == 0 && timeout_ms > 0) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        long ns = ts.tv_nsec + (long)timeout_ms * 1000000L;
        ts.tv_sec += ns / 1000000000L;
        ts.tv_nsec = ns % 1000000000L;
        pthread_cond_timedwait(&g_q_cond, &g_q_mutex, &ts);
    }
    if (g_q_count > 0) {
        *out_ev = g_queue[g_q_head];
        g_q_head = (g_q_head + 1) % EVT_QUEUE_CAP;
        g_q_count--;
        pthread_mutex_unlock(&g_q_mutex);
        return 1;
    }
    pthread_mutex_unlock(&g_q_mutex);
    out_ev->type = EVT_NONE;
    return 0;
}

int input_is_touch_connected(void)
{
    return (g_ts_fd >= 0 && !g_headless);
}

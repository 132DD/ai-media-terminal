#include "common.h"
#include "lcd_gfx.h"
#include "font_utf8.h"
#include "input.h"
#include "player.h"
#include "ai_client.h"
#include "ui_pages.h"

#include <libgen.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t g_sig_quit = 0;

static void on_sig(int sig)
{
    (void)sig;
    g_sig_quit = 1;
}

static void resolve_base_dir(const char *argv0, char *out, size_t out_sz)
{
    char tmp[256];
    if (readlink("/proc/self/exe", tmp, sizeof(tmp) - 1) > 0) {
        char *dir = dirname(tmp);
        snprintf(out, out_sz, "%s", dir);
        return;
    }
    if (argv0 && strchr(argv0, '/')) {
        snprintf(tmp, sizeof(tmp), "%s", argv0);
        snprintf(out, out_sz, "%s", dirname(tmp));
        return;
    }
    snprintf(out, out_sz, ".");
}

int main(int argc, char **argv)
{
    int headless = 0;
    int self_render = 0;
    int prewarm_wf = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--headless") == 0) headless = 1;
        else if (strcmp(argv[i], "--self-render-pages") == 0) {
            headless = 1;
            self_render = 1;
        } else if (strcmp(argv[i], "--prewarm-waveforms") == 0) {
            headless = 1;
            prewarm_wf = 1;
        }
    }

    srand((unsigned int)time(NULL));
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);
    signal(SIGPIPE, SIG_IGN);

    char base_dir[256];
    resolve_base_dir(argv[0], base_dir, sizeof(base_dir));

    if (gfx_init(headless) != 0) {
        fprintf(stderr, "无法初始化 LCD 虚拟屏 (/dev/ubuntu_lcd)。请确认已运行 load_drv.sh 加载虚拟屏驱动\n");
        return 1;
    }

    char f16[300], f24[300];
    snprintf(f16, sizeof(f16), "%s/assets/fonts/zh_font16.bin", base_dir);
    snprintf(f24, sizeof(f24), "%s/assets/fonts/zh_font24.bin", base_dir);
    font_init(f16, f24);
    player_init();
    ai_client_init(base_dir);

    AppContext *ctx = (AppContext *)calloc(1, sizeof(AppContext));
    if (!ctx) {
        gfx_cleanup();
        return 1;
    }
    ui_init(ctx, base_dir);

    if (prewarm_wf) {
        char wf_dir[300];
        snprintf(wf_dir, sizeof(wf_dir), "%s/data/waveforms", base_dir);
        WaveformData *wf = (WaveformData *)calloc(1, sizeof(WaveformData));
        int ok = 0;
        for (int i = 0; wf && i < ctx->lib.track_count; i++) {
            const Track *t = &ctx->lib.tracks[i];
            if (player_load_or_compute_waveform(t, wf_dir, wf) == 0) {
                printf("[prewarm] %s (%s) -> fps=%d slices=%d\n", t->id, t->title, wf->fps, wf->slice_count);
                ok++;
            } else {
                printf("[prewarm] FAILED %s (%s)\n", t->id, t->file_path);
            }
        }
        int rc = (ok == ctx->lib.track_count) ? 0 : 1;
        free(wf);
        free(ctx);
        ai_client_cleanup();
        player_cleanup();
        font_cleanup();
        gfx_cleanup();
        return rc;
    }

    if (self_render) {
        char pdir[300];
        snprintf(pdir, sizeof(pdir), "%s/data/preview_check", base_dir);
        int rc = ui_self_render_all_pages(ctx, pdir);
        printf("[self-render] rendered 12 pages to %s (rc=%d)\n", pdir, rc);
        free(ctx);
        ai_client_cleanup();
        player_cleanup();
        font_cleanup();
        gfx_cleanup();
        return rc == 0 ? 0 : 1;
    }

    if (input_init(headless) != 0) {
        fprintf(stderr, "输入线程启动失败\n");
        free(ctx);
        ai_client_cleanup();
        player_cleanup();
        font_cleanup();
        gfx_cleanup();
        return 1;
    }

    printf("============================================================\n");
    printf(" AI 个性化多媒体终端已启动 (base=%s)\n", base_dir);
    printf(" 提示: 可直接在虚拟屏点击触控，也可在此终端输入中文自然语言需求\n");
    printf(" 输入 :quit 或按 Ctrl+C 安全退出。\n");
    printf("============================================================\n");
    fflush(stdout);

    struct timespec last_ts, cur_ts;
    clock_gettime(CLOCK_MONOTONIC, &last_ts);

    ui_render(ctx);

    while (!g_sig_quit && !ctx->quit_requested) {
        InputEvent ev;
        if (input_poll_event(&ev, 33)) {
            if (ev.type == EVT_TOUCH) {
                ui_handle_touch(ctx, ev.x, ev.y);
            } else if (ev.type == EVT_TEXT_LINE) {
                ui_handle_text_line(ctx, ev.text);
            } else if (ev.type == EVT_QUIT) {
                break;
            }
        }

        clock_gettime(CLOCK_MONOTONIC, &cur_ts);
        double dt = (double)(cur_ts.tv_sec - last_ts.tv_sec) +
                    (double)(cur_ts.tv_nsec - last_ts.tv_nsec) / 1e9;
        last_ts = cur_ts;
        if (dt < 0.0 || dt > 1.0) dt = 0.08;

        ui_tick(ctx, dt);
        if (ctx->dirty) {
            ui_render(ctx);
        }
    }

    /* 退出前持久化断点、记录与安全释放资源 */
    ListenEvent stop_ev;
    player_stop(END_STOP_EXIT, &stop_ev);
    if (stop_ev.track_id[0]) {
        userdata_append_event(&ctx->store, &stop_ev);
    }
    userdata_save_profile(&ctx->store, ctx->store.active_user_idx);

    input_cleanup();
    ai_client_cleanup();
    player_cleanup();
    font_cleanup();
    gfx_cleanup();
    free(ctx);

    printf("终端已安全退出。\n");
    return 0;
}

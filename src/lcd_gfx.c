#include "lcd_gfx.h"

#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static int g_lcd_fd = -1;
static uint32_t *g_fb_map = NULL;
static uint32_t g_backbuf[LCD_W * LCD_H];
static int g_headless = 0;

int gfx_init(int headless)
{
    g_headless = headless;
    memset(g_backbuf, 0, sizeof(g_backbuf));
    if (headless) {
        return 0;
    }
    g_lcd_fd = open("/dev/ubuntu_lcd", O_RDWR);
    if (g_lcd_fd < 0) {
        perror("[lcd_gfx] open /dev/ubuntu_lcd failed");
        return -1;
    }
    g_fb_map = (uint32_t *)mmap(NULL, (size_t)LCD_W * LCD_H * 4,
                                PROT_READ | PROT_WRITE, MAP_SHARED, g_lcd_fd, 0);
    if (g_fb_map == MAP_FAILED) {
        perror("[lcd_gfx] mmap /dev/ubuntu_lcd failed");
        g_fb_map = NULL;
        close(g_lcd_fd);
        g_lcd_fd = -1;
        return -1;
    }
    return 0;
}

void gfx_cleanup(void)
{
    if (g_fb_map && g_fb_map != MAP_FAILED) {
        munmap(g_fb_map, (size_t)LCD_W * LCD_H * 4);
        g_fb_map = NULL;
    }
    if (g_lcd_fd >= 0) {
        close(g_lcd_fd);
        g_lcd_fd = -1;
    }
}

int gfx_is_hw_connected(void)
{
    return (g_fb_map != NULL && !g_headless);
}

uint32_t *gfx_backbuffer(void)
{
    return g_backbuf;
}

void gfx_flush(void)
{
    if (g_fb_map) {
        memcpy(g_fb_map, g_backbuf, sizeof(g_backbuf));
    }
}

ThemePalette gfx_get_palette(ThemeMode mode)
{
    ThemePalette p;
    if (mode == THEME_LIGHT) {
        /* Warm Porcelain Light */
        p.bg         = 0x00EEF3FA;
        p.bg_top     = 0x00F6F9FE;
        p.bg_bot     = 0x00E4ECF7;
        p.glow1      = 0x00BFDBFE;
        p.glow2      = 0x0099F6E4;
        p.card       = 0x00FFFFFF;
        p.card_bot   = 0x00F7FAFF;
        p.card_alt   = 0x00EEF3FB;
        p.border     = 0x00D4DFEE;
        p.border_hi  = 0x00FFFFFF;
        p.text       = 0x000F172A;
        p.text_dim   = 0x00475569;
        p.text_muted = 0x007C8CA3;
        p.accent     = 0x002563EB;
        p.accent_end = 0x000891B2;
        p.accent2    = 0x000D9488;
        p.accent2_end= 0x0006B6D4;
        p.ok         = 0x0010B981;
        p.warn       = 0x00D97706;
        p.danger     = 0x00E11D48;
        p.topbar     = 0x001E293B;
        p.pill_bg    = 0x00E2E8F0;
    } else {
        /* Obsidian Aurora Dark */
        p.bg         = 0x00090E1A;
        p.bg_top     = 0x00070B14;
        p.bg_bot     = 0x000F172A;
        p.glow1      = 0x003730A3;
        p.glow2      = 0x000E7490;
        p.card       = 0x00151E32;
        p.card_bot   = 0x00101727;
        p.card_alt   = 0x001C2740;
        p.border     = 0x002A3958;
        p.border_hi  = 0x003E537D;
        p.text       = 0x00F1F5F9;
        p.text_dim   = 0x0094A3B8;
        p.text_muted = 0x0064748B;
        p.accent     = 0x004F46E5;
        p.accent_end = 0x0006B6D4;
        p.accent2    = 0x000EA5E9;
        p.accent2_end= 0x0014B8A6;
        p.ok         = 0x0010B981;
        p.warn       = 0x00F59E0B;
        p.danger     = 0x00F43F5E;
        p.topbar     = 0x000B1120;
        p.pill_bg    = 0x001E293B;
    }
    return p;
}

uint32_t gfx_lerp_color(uint32_t c0, uint32_t c1, uint8_t t)
{
    uint32_t inv = 255 - t;
    uint32_t r = (((c0 >> 16) & 0xFF) * inv + ((c1 >> 16) & 0xFF) * t) / 255;
    uint32_t g = (((c0 >> 8) & 0xFF) * inv + ((c1 >> 8) & 0xFF) * t) / 255;
    uint32_t b = ((c0 & 0xFF) * inv + (c1 & 0xFF) * t) / 255;
    return (r << 16) | (g << 8) | b;
}

void gfx_clear(uint32_t color)
{
    for (int i = 0; i < LCD_W * LCD_H; i++) {
        g_backbuf[i] = color;
    }
}

void gfx_put_pixel(int x, int y, uint32_t color)
{
    if ((unsigned)x >= LCD_W || (unsigned)y >= LCD_H) return;
    g_backbuf[y * LCD_W + x] = color;
}

void gfx_blend_pixel(int x, int y, uint32_t color, uint8_t alpha)
{
    if ((unsigned)x >= LCD_W || (unsigned)y >= LCD_H || alpha == 0) return;
    if (alpha == 255) {
        g_backbuf[y * LCD_W + x] = color;
        return;
    }
    uint32_t bg = g_backbuf[y * LCD_W + x];
    uint32_t sr = (color >> 16) & 0xFF;
    uint32_t sg = (color >> 8) & 0xFF;
    uint32_t sb = color & 0xFF;
    uint32_t dr = (bg >> 16) & 0xFF;
    uint32_t dg = (bg >> 8) & 0xFF;
    uint32_t db = bg & 0xFF;
    uint32_t inv = 255 - alpha;
    uint32_t r = (sr * alpha + dr * inv) / 255;
    uint32_t g = (sg * alpha + dg * inv) / 255;
    uint32_t b = (sb * alpha + db * inv) / 255;
    g_backbuf[y * LCD_W + x] = (r << 16) | (g << 8) | b;
}

void gfx_fill_rect(int x, int y, int w, int h, uint32_t color)
{
    if (w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w;
    int y1 = y + h;
    if (x1 > LCD_W) x1 = LCD_W;
    if (y1 > LCD_H) y1 = LCD_H;
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = &g_backbuf[yy * LCD_W];
        for (int xx = x0; xx < x1; xx++) {
            row[xx] = color;
        }
    }
}

void gfx_draw_rect(int x, int y, int w, int h, uint32_t color)
{
    if (w <= 0 || h <= 0) return;
    gfx_fill_rect(x, y, w, 1, color);
    gfx_fill_rect(x, y + h - 1, w, 1, color);
    gfx_fill_rect(x, y, 1, h, color);
    gfx_fill_rect(x + w - 1, y, 1, h, color);
}

static int inside_round_rect(int dx, int dy, int w, int h, int r)
{
    if (dx < r && dy < r) {
        int cx = r - dx - 1, cy = r - dy - 1;
        return cx * cx + cy * cy <= r * r;
    }
    if (dx >= w - r && dy < r) {
        int cx = dx - (w - r), cy = r - dy - 1;
        return cx * cx + cy * cy <= r * r;
    }
    if (dx < r && dy >= h - r) {
        int cx = r - dx - 1, cy = dy - (h - r);
        return cx * cx + cy * cy <= r * r;
    }
    if (dx >= w - r && dy >= h - r) {
        int cx = dx - (w - r), cy = dy - (h - r);
        return cx * cx + cy * cy <= r * r;
    }
    return 1;
}

void gfx_fill_round_rect(int x, int y, int w, int h, int r, uint32_t color)
{
    if (w <= 0 || h <= 0) return;
    if (r <= 0) { gfx_fill_rect(x, y, w, h, color); return; }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    gfx_fill_rect(x + r, y, w - 2 * r, h, color);
    gfx_fill_rect(x, y + r, r, h - 2 * r, color);
    gfx_fill_rect(x + w - r, y + r, r, h - 2 * r, color);

    int rr = r * r;
    for (int dy = 0; dy < r; dy++) {
        for (int dx = 0; dx < r; dx++) {
            int ddx = r - 1 - dx;
            int ddy = r - 1 - dy;
            if (ddx * ddx + ddy * ddy <= rr) {
                gfx_put_pixel(x + dx, y + dy, color);
                gfx_put_pixel(x + w - 1 - dx, y + dy, color);
                gfx_put_pixel(x + dx, y + h - 1 - dy, color);
                gfx_put_pixel(x + w - 1 - dx, y + h - 1 - dy, color);
            }
        }
    }
}

void gfx_draw_round_rect(int x, int y, int w, int h, int r, uint32_t color)
{
    if (w <= 0 || h <= 0) return;
    if (r <= 0) { gfx_draw_rect(x, y, w, h, color); return; }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    gfx_fill_rect(x + r, y, w - 2 * r, 1, color);
    gfx_fill_rect(x + r, y + h - 1, w - 2 * r, 1, color);
    gfx_fill_rect(x, y + r, 1, h - 2 * r, color);
    gfx_fill_rect(x + w - 1, y + r, 1, h - 2 * r, color);

    int rr_out = r * r;
    int rr_in = (r - 1) * (r - 1);
    for (int dy = 0; dy < r; dy++) {
        for (int dx = 0; dx < r; dx++) {
            int ddx = r - 1 - dx;
            int ddy = r - 1 - dy;
            int d2 = ddx * ddx + ddy * ddy;
            if (d2 <= rr_out && d2 >= rr_in) {
                gfx_put_pixel(x + dx, y + dy, color);
                gfx_put_pixel(x + w - 1 - dx, y + dy, color);
                gfx_put_pixel(x + dx, y + h - 1 - dy, color);
                gfx_put_pixel(x + w - 1 - dx, y + h - 1 - dy, color);
            }
        }
    }
}

void gfx_draw_line(int x0, int y0, int x1, int y1, uint32_t color)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gfx_put_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void gfx_fill_circle(int cx, int cy, int r, uint32_t color)
{
    int rr = r * r;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= rr) {
                gfx_put_pixel(cx + dx, cy + dy, color);
            }
        }
    }
}

void gfx_fill_vgrad(int x, int y, int w, int h, uint32_t c_top, uint32_t c_bot)
{
    if (w <= 0 || h <= 0) return;
    int denom = h > 1 ? (h - 1) : 1;
    for (int dy = 0; dy < h; dy++) {
        uint8_t t = (uint8_t)((dy * 255) / denom);
        gfx_fill_rect(x, y + dy, w, 1, gfx_lerp_color(c_top, c_bot, t));
    }
}

void gfx_fill_hgrad(int x, int y, int w, int h, uint32_t c_left, uint32_t c_right)
{
    if (w <= 0 || h <= 0) return;
    int denom = w > 1 ? (w - 1) : 1;
    for (int dx = 0; dx < w; dx++) {
        uint8_t t = (uint8_t)((dx * 255) / denom);
        gfx_fill_rect(x + dx, y, 1, h, gfx_lerp_color(c_left, c_right, t));
    }
}

void gfx_fill_round_rect_grad(int x, int y, int w, int h, int r, uint32_t c_top, uint32_t c_bot, int top_sheen)
{
    if (w <= 0 || h <= 0) return;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    int denom = h > 1 ? (h - 1) : 1;
    for (int dy = 0; dy < h; dy++) {
        uint8_t t = (uint8_t)((dy * 255) / denom);
        uint32_t col = gfx_lerp_color(c_top, c_bot, t);
        int x0 = 0, x1 = w;
        if (dy < r) {
            int cy = r - dy - 1;
            int dx_off = r - (int)sqrt((double)(r * r - cy * cy));
            x0 = dx_off;
            x1 = w - dx_off;
        } else if (dy >= h - r) {
            int cy = dy - (h - r);
            int dx_off = r - (int)sqrt((double)(r * r - cy * cy));
            x0 = dx_off;
            x1 = w - dx_off;
        }
        gfx_fill_rect(x + x0, y + dy, x1 - x0, 1, col);
        if (top_sheen && dy == 1 && x1 - x0 > 4) {
            for (int px = x + x0 + 2; px < x + x1 - 2; px++) {
                gfx_blend_pixel(px, y + dy, 0x00FFFFFF, 36);
            }
        }
    }
}

void gfx_fill_round_rect_alpha(int x, int y, int w, int h, int r, uint32_t color, uint8_t alpha)
{
    if (w <= 0 || h <= 0 || alpha == 0) return;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    for (int dy = 0; dy < h; dy++) {
        int yy = y + dy;
        if ((unsigned)yy >= LCD_H) continue;
        for (int dx = 0; dx < w; dx++) {
            int xx = x + dx;
            if ((unsigned)xx >= LCD_W) continue;
            if (r <= 0 || inside_round_rect(dx, dy, w, h, r)) {
                gfx_blend_pixel(xx, yy, color, alpha);
            }
        }
    }
}

void gfx_draw_soft_shadow(int x, int y, int w, int h, int r, int spread, uint8_t max_alpha)
{
    for (int s = spread; s >= 1; s -= 2) {
        uint8_t a = (uint8_t)((max_alpha * (spread - s + 1)) / (spread * 2 + 1));
        gfx_fill_round_rect_alpha(x - s / 2, y + 2 + s / 2, w + s, h + s, r + s / 2, 0x00000000, a);
    }
}

void gfx_draw_radial_glow(int cx, int cy, int radius, uint32_t color, uint8_t max_alpha)
{
    if (radius <= 0 || max_alpha == 0) return;
    int x0 = cx - radius < 0 ? 0 : cx - radius;
    int y0 = cy - radius < 0 ? 0 : cy - radius;
    int x1 = cx + radius >= LCD_W ? LCD_W - 1 : cx + radius;
    int y1 = cy + radius >= LCD_H ? LCD_H - 1 : cy + radius;
    int rr = radius * radius;
    for (int yy = y0; yy <= y1; yy++) {
        int dy = yy - cy;
        for (int xx = x0; xx <= x1; xx++) {
            int dx = xx - cx;
            int d2 = dx * dx + dy * dy;
            if (d2 < rr) {
                int falloff = 255 - (d2 * 255) / rr;
                uint8_t a = (uint8_t)((max_alpha * falloff * falloff) / (255 * 255));
                if (a > 0) gfx_blend_pixel(xx, yy, color, a);
            }
        }
    }
}

void gfx_draw_ring(int cx, int cy, int r_out, int r_in, uint32_t color)
{
    int ro2 = r_out * r_out;
    int ri2 = r_in * r_in;
    for (int dy = -r_out; dy <= r_out; dy++) {
        for (int dx = -r_out; dx <= r_out; dx++) {
            int d2 = dx * dx + dy * dy;
            if (d2 <= ro2 && d2 >= ri2) {
                gfx_put_pixel(cx + dx, cy + dy, color);
            }
        }
    }
}

void gfx_fill_circle_alpha(int cx, int cy, int r, uint32_t color, uint8_t alpha)
{
    int rr = r * r;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= rr) {
                gfx_blend_pixel(cx + dx, cy + dy, color, alpha);
            }
        }
    }
}

static void fill_triangle_right(int x0, int y0, int w, int h, uint32_t color)
{
    for (int dy = 0; dy < h; dy++) {
        int dist = abs(dy - h / 2);
        int span = ((h / 2 - dist) * w) / (h / 2 > 0 ? h / 2 : 1);
        if (span > 0) gfx_fill_rect(x0, y0 + dy, span, 1, color);
    }
}

static void fill_triangle_left(int x_tip, int y0, int w, int h, uint32_t color)
{
    for (int dy = 0; dy < h; dy++) {
        int dist = abs(dy - h / 2);
        int span = ((h / 2 - dist) * w) / (h / 2 > 0 ? h / 2 : 1);
        if (span > 0) gfx_fill_rect(x_tip + w - span, y0 + dy, span, 1, color);
    }
}

void gfx_draw_icon(GfxIcon icon, int cx, int cy, int sz, uint32_t color)
{
    int h = sz / 2;
    switch (icon) {
        case ICON_PLAY:
            fill_triangle_right(cx - h / 2, cy - h + 1, sz - 2, sz - 2, color);
            break;
        case ICON_PAUSE:
            gfx_fill_round_rect(cx - h + 2, cy - h + 2, 4, sz - 4, 1, color);
            gfx_fill_round_rect(cx + 2, cy - h + 2, 4, sz - 4, 1, color);
            break;
        case ICON_PREV:
            gfx_fill_rect(cx - h + 1, cy - h + 2, 3, sz - 4, color);
            fill_triangle_left(cx - h + 4, cy - h + 2, sz - 6, sz - 4, color);
            break;
        case ICON_NEXT:
            fill_triangle_right(cx - h + 1, cy - h + 2, sz - 6, sz - 4, color);
            gfx_fill_rect(cx + h - 4, cy - h + 2, 3, sz - 4, color);
            break;
        case ICON_HEART:
            gfx_fill_circle(cx - 3, cy - 2, 4, color);
            gfx_fill_circle(cx + 3, cy - 2, 4, color);
            for (int row = 0; row <= 6; row++) {
                int span = 7 - row;
                gfx_fill_rect(cx - span, cy + row - 1, span * 2 + 1, 1, color);
            }
            break;
        case ICON_BACK:
            gfx_fill_rect(cx - 3, cy - 1, 9, 2, color);
            gfx_draw_line(cx - 5, cy, cx + 1, cy - 6, color);
            gfx_draw_line(cx - 4, cy, cx + 2, cy - 6, color);
            gfx_draw_line(cx - 5, cy, cx + 1, cy + 6, color);
            gfx_draw_line(cx - 4, cy, cx + 2, cy + 6, color);
            break;
        case ICON_THEME:
            gfx_draw_ring(cx, cy, h - 1, h - 3, color);
            gfx_fill_circle(cx, cy, 3, color);
            break;
        case ICON_MUSIC:
            gfx_fill_circle(cx - 4, cy + 4, 3, color);
            gfx_fill_circle(cx + 4, cy + 2, 3, color);
            gfx_fill_rect(cx - 2, cy - 6, 2, 10, color);
            gfx_fill_rect(cx + 6, cy - 8, 2, 10, color);
            gfx_fill_rect(cx - 2, cy - 8, 10, 3, color);
            break;
        case ICON_PHOTO:
            gfx_draw_round_rect(cx - h, cy - h + 2, sz, sz - 4, 3, color);
            gfx_fill_circle(cx - 3, cy - 2, 2, color);
            gfx_draw_line(cx - h + 2, cy + h - 4, cx - 1, cy, color);
            gfx_draw_line(cx - 1, cy, cx + 3, cy + 3, color);
            gfx_draw_line(cx + 3, cy + 3, cx + h - 2, cy - 1, color);
            break;
        case ICON_VIDEO:
            gfx_draw_round_rect(cx - h, cy - h + 2, sz, sz - 4, 3, color);
            fill_triangle_right(cx - 3, cy - 4, 7, 8, color);
            break;
        case ICON_SPARKLE:
            gfx_fill_rect(cx - 1, cy - h, 2, sz, color);
            gfx_fill_rect(cx - h, cy - 1, sz, 2, color);
            gfx_fill_circle(cx, cy, 3, color);
            break;
        case ICON_RADIO:
            gfx_fill_circle(cx, cy + 2, 2, color);
            gfx_draw_ring(cx, cy + 2, 5, 4, color);
            gfx_draw_ring(cx, cy + 2, 8, 7, color);
            break;
        case ICON_MINUS:
            gfx_draw_ring(cx, cy, 7, 5, color);
            gfx_fill_rect(cx - 4, cy - 1, 9, 2, color);
            break;
        case ICON_USERS:
            gfx_fill_circle(cx - 3, cy - 3, 3, color);
            gfx_fill_circle(cx + 4, cy - 2, 2, color);
            gfx_fill_round_rect(cx - 7, cy + 1, 8, 5, 2, color);
            gfx_fill_round_rect(cx + 1, cy + 2, 6, 4, 2, color);
            break;
        case ICON_LINK:
            gfx_draw_ring(cx - 3, cy, 4, 2, color);
            gfx_draw_ring(cx + 3, cy, 4, 2, color);
            gfx_fill_rect(cx - 2, cy - 1, 5, 2, color);
            break;
        case ICON_CHART:
            gfx_fill_rect(cx - 6, cy + 1, 3, 5, color);
            gfx_fill_rect(cx - 1, cy - 3, 3, 9, color);
            gfx_fill_rect(cx + 4, cy - 6, 3, 12, color);
            break;
        case ICON_TEAM:
            gfx_fill_circle(cx, cy - 4, 3, color);
            gfx_fill_round_rect(cx - 6, cy + 1, 12, 6, 3, color);
            break;
        case ICON_SETTINGS:
            gfx_draw_ring(cx, cy, h - 2, h - 4, color);
            gfx_fill_circle(cx, cy, 2, color);
            gfx_fill_rect(cx - 1, cy - h, 2, 3, color);
            gfx_fill_rect(cx - 1, cy + h - 2, 2, 3, color);
            gfx_fill_rect(cx - h, cy - 1, 3, 2, color);
            gfx_fill_rect(cx + h - 2, cy - 1, 3, 2, color);
            break;
        default:
            break;
    }
}

void gfx_draw_album_art(int x, int y, int w, int h, int r, int track_idx, const char *genre)
{
    static const uint32_t pal_top[6] = {0x004F46E5, 0x000284C7, 0x00DB2777, 0x00059669, 0x00D97706, 0x007C3AED};
    static const uint32_t pal_bot[6] = {0x0006B6D4, 0x0014B8A6, 0x00F97316, 0x000EA5E9, 0x00E11D48, 0x00EC4899};
    int pidx = abs(track_idx) % 6;
    if (genre) {
        if (strstr(genre, "纯音乐") || strstr(genre, "Lo-Fi")) pidx = 0;
        else if (strstr(genre, "民谣") || strstr(genre, "国风")) pidx = 3;
        else if (strstr(genre, "电子") || strstr(genre, "摇滚")) pidx = 5;
        else if (strstr(genre, "爵士") || strstr(genre, "氛围")) pidx = 1;
        else if (strstr(genre, "流行")) pidx = 2;
    }
    gfx_fill_round_rect_grad(x, y, w, h, r, pal_top[pidx], pal_bot[pidx], 1);
    int cx = x + w / 2, cy = y + h / 2;
    int vr = (w < h ? w : h) * 34 / 100;
    gfx_fill_circle_alpha(cx, cy, vr, 0x00090E1A, 150);
    gfx_draw_ring(cx, cy, vr, vr - 1, 0x00FFFFFF);
    gfx_fill_circle(cx, cy, vr / 3 + 2, pal_top[pidx]);
    gfx_fill_circle(cx, cy, 3, 0x00FFFFFF);
}

void gfx_blit_rgb_rect(int dst_x, int dst_y, int w, int h, const uint32_t *rgb_pixels)
{
    if (!rgb_pixels || w <= 0 || h <= 0) return;
    for (int row = 0; row < h; row++) {
        int yy = dst_y + row;
        if ((unsigned)yy >= LCD_H) continue;
        int x_start = 0;
        int x_end = w;
        if (dst_x < 0) x_start = -dst_x;
        if (dst_x + x_end > LCD_W) x_end = LCD_W - dst_x;
        if (x_end <= x_start) continue;
        memcpy(&g_backbuf[yy * LCD_W + dst_x + x_start],
               &rgb_pixels[row * w + x_start],
               (size_t)(x_end - x_start) * sizeof(uint32_t));
    }
}

static uint16_t rd_le16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int gfx_draw_bmp_rect(const char *bmp_path, int dst_x, int dst_y, int dst_w, int dst_h)
{
    if (!bmp_path || !bmp_path[0] || dst_w <= 0 || dst_h <= 0) return -1;
    FILE *fp = fopen(bmp_path, "rb");
    if (!fp) return -1;

    uint8_t hdr[54];
    if (fread(hdr, 1, 54, fp) != 54 || hdr[0] != 'B' || hdr[1] != 'M') {
        fclose(fp);
        return -1;
    }

    uint32_t data_off = rd_le32(&hdr[10]);
    int32_t bw = (int32_t)rd_le32(&hdr[18]);
    int32_t bh = (int32_t)rd_le32(&hdr[22]);
    uint16_t bpp = rd_le16(&hdr[28]);
    uint32_t comp = rd_le32(&hdr[30]);

    int top_down = 0;
    if (bh < 0) {
        top_down = 1;
        bh = -bh;
    }
    if (bw <= 0 || bh <= 0 || bw > 4096 || bh > 4096 || (bpp != 24 && bpp != 32) || comp != 0) {
        fclose(fp);
        return -1;
    }

    int bytes_pp = bpp / 8;
    size_t row_stride = ((size_t)bw * bytes_pp + 3) & ~((size_t)3);
    uint8_t *pix = (uint8_t *)malloc(row_stride * (size_t)bh);
    if (!pix) {
        fclose(fp);
        return -1;
    }
    if (fseek(fp, (long)data_off, SEEK_SET) != 0 ||
        fread(pix, 1, row_stride * (size_t)bh, fp) != row_stride * (size_t)bh) {
        free(pix);
        fclose(fp);
        return -1;
    }
    fclose(fp);

    for (int dy = 0; dy < dst_h; dy++) {
        int out_y = dst_y + dy;
        if ((unsigned)out_y >= LCD_H) continue;
        int sy = (int)(((long)dy * bh) / dst_h);
        int src_row = top_down ? sy : (bh - 1 - sy);
        const uint8_t *row_ptr = pix + (size_t)src_row * row_stride;
        for (int dx = 0; dx < dst_w; dx++) {
            int out_x = dst_x + dx;
            if ((unsigned)out_x >= LCD_W) continue;
            int sx = (int)(((long)dx * bw) / dst_w);
            const uint8_t *px = row_ptr + (size_t)sx * bytes_pp;
            uint32_t col = ((uint32_t)px[2] << 16) | ((uint32_t)px[1] << 8) | (uint32_t)px[0];
            g_backbuf[out_y * LCD_W + out_x] = col;
        }
    }

    free(pix);
    return 0;
}

int gfx_draw_bmp_full(const char *bmp_path)
{
    return gfx_draw_bmp_rect(bmp_path, 0, 0, LCD_W, LCD_H);
}

int gfx_save_bmp(const char *bmp_path)
{
    FILE *fp = fopen(bmp_path, "wb");
    if (!fp) return -1;

    uint32_t img_sz = LCD_W * LCD_H * 3;
    uint32_t file_sz = 54 + img_sz;
    uint8_t hdr[54];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_sz & 0xFF);
    hdr[3] = (uint8_t)((file_sz >> 8) & 0xFF);
    hdr[4] = (uint8_t)((file_sz >> 16) & 0xFF);
    hdr[5] = (uint8_t)((file_sz >> 24) & 0xFF);
    hdr[10] = 54;
    hdr[14] = 40;
    hdr[18] = (uint8_t)(LCD_W & 0xFF);
    hdr[19] = (uint8_t)((LCD_W >> 8) & 0xFF);
    hdr[22] = (uint8_t)(LCD_H & 0xFF);
    hdr[23] = (uint8_t)((LCD_H >> 8) & 0xFF);
    hdr[26] = 1;
    hdr[28] = 24;
    hdr[34] = (uint8_t)(img_sz & 0xFF);
    hdr[35] = (uint8_t)((img_sz >> 8) & 0xFF);
    hdr[36] = (uint8_t)((img_sz >> 16) & 0xFF);
    hdr[37] = (uint8_t)((img_sz >> 24) & 0xFF);

    if (fwrite(hdr, 1, 54, fp) != 54) {
        fclose(fp);
        return -1;
    }

    uint8_t row[LCD_W * 3];
    for (int y = LCD_H - 1; y >= 0; y--) {
        for (int x = 0; x < LCD_W; x++) {
            uint32_t c = g_backbuf[y * LCD_W + x];
            row[x * 3 + 0] = (uint8_t)(c & 0xFF);
            row[x * 3 + 1] = (uint8_t)((c >> 8) & 0xFF);
            row[x * 3 + 2] = (uint8_t)((c >> 16) & 0xFF);
        }
        if (fwrite(row, 1, sizeof(row), fp) != sizeof(row)) {
            fclose(fp);
            return -1;
        }
    }
    fclose(fp);
    return 0;
}

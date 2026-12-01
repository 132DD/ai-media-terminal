#include "font_utf8.h"
#include "lcd_gfx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint16_t size;
    uint16_t glyph_bytes;
    uint32_t count;
    uint8_t *data;      /* raw records buffer */
    size_t record_stride;
} FontPack;

static FontPack g_f16;
static FontPack g_f24;

static int load_pack(const char *path, FontPack *pack)
{
    memset(pack, 0, sizeof(*pack));
    if (!path) return -1;
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;

    uint8_t hdr[16];
    if (fread(hdr, 1, 16, fp) != 16 || memcmp(hdr, "ZFNT", 4) != 0) {
        fclose(fp);
        return -1;
    }
    pack->size = (uint16_t)hdr[4] | ((uint16_t)hdr[5] << 8);
    pack->glyph_bytes = (uint16_t)hdr[6] | ((uint16_t)hdr[7] << 8);
    pack->count = (uint32_t)hdr[8] | ((uint32_t)hdr[9] << 8) |
                  ((uint32_t)hdr[10] << 16) | ((uint32_t)hdr[11] << 24);
    pack->record_stride = 8 + (size_t)pack->glyph_bytes;

    size_t total_bytes = (size_t)pack->count * pack->record_stride;
    pack->data = (uint8_t *)malloc(total_bytes);
    if (!pack->data) {
        fclose(fp);
        pack->count = 0;
        return -1;
    }
    if (fread(pack->data, 1, total_bytes, fp) != total_bytes) {
        free(pack->data);
        pack->data = NULL;
        pack->count = 0;
        fclose(fp);
        return -1;
    }
    fclose(fp);
    return 0;
}

int font_init(const char *font16_path, const char *font24_path)
{
    int r1 = load_pack(font16_path, &g_f16);
    int r2 = load_pack(font24_path, &g_f24);
    if (r1 != 0 && r2 != 0) {
        fprintf(stderr, "[font_utf8] warning: failed to load font packs\n");
        return -1;
    }
    return 0;
}

void font_cleanup(void)
{
    free(g_f16.data);
    free(g_f24.data);
    memset(&g_f16, 0, sizeof(g_f16));
    memset(&g_f24, 0, sizeof(g_f24));
}

static uint32_t next_utf8_cp(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p;
    if (!s || !*s) return 0;
    uint32_t cp = 0;
    if (s[0] < 0x80) {
        cp = s[0];
        *p += 1;
    } else if ((s[0] & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
        cp = ((uint32_t)(s[0] & 0x1F) << 6) | (s[1] & 0x3F);
        *p += 2;
    } else if ((s[0] & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        cp = ((uint32_t)(s[0] & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        *p += 3;
    } else if ((s[0] & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        cp = ((uint32_t)(s[0] & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
             ((uint32_t)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        *p += 4;
    } else {
        cp = '?';
        *p += 1;
    }
    return cp;
}

static const uint8_t *find_glyph(const FontPack *pack, uint32_t cp, uint8_t *out_adv)
{
    if (!pack || !pack->data || pack->count == 0) return NULL;
    uint32_t lo = 0, hi = pack->count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        const uint8_t *rec = pack->data + (size_t)mid * pack->record_stride;
        uint32_t mid_cp = (uint32_t)rec[0] | ((uint32_t)rec[1] << 8) |
                          ((uint32_t)rec[2] << 16) | ((uint32_t)rec[3] << 24);
        if (mid_cp == cp) {
            *out_adv = rec[4];
            return rec + 8;
        }
        if (mid_cp < cp) lo = mid + 1;
        else hi = mid;
    }
    return NULL;
}

static int draw_glyph_cp(int x, int y, uint32_t cp, int px_size, uint32_t color)
{
    const FontPack *pack = (px_size >= 20 && g_f24.data) ? &g_f24 : &g_f16;
    uint8_t adv = 0;
    const uint8_t *bmp = find_glyph(pack, cp, &adv);
    if (!bmp && pack != &g_f16 && g_f16.data) {
        pack = &g_f16;
        bmp = find_glyph(pack, cp, &adv);
    }
    if (!bmp) {
        /* fallback box for truly unknown codepoint */
        int w = (cp < 0x80) ? (px_size / 2) : px_size;
        gfx_draw_rect(x + 2, y + 2, w - 4, px_size - 4, color);
        return w;
    }

    int sz = pack->size;
    for (int gy = 0; gy < sz; gy++) {
        for (int gx = 0; gx < sz; gx += 2) {
            uint8_t byte_val = bmp[(gy * sz + gx) / 2];
            uint8_t a0 = (byte_val >> 4) * 17;
            uint8_t a1 = (byte_val & 0x0F) * 17;
            if (a0) gfx_blend_pixel(x + gx, y + gy, color, a0);
            if (a1) gfx_blend_pixel(x + gx + 1, y + gy, color, a1);
        }
    }
    return adv > 0 ? (int)adv : sz;
}

static int measure_cp_width(uint32_t cp, int px_size)
{
    const FontPack *pack = (px_size >= 20 && g_f24.data) ? &g_f24 : &g_f16;
    uint8_t adv = 0;
    if (find_glyph(pack, cp, &adv)) return adv;
    if (pack != &g_f16 && find_glyph(&g_f16, cp, &adv)) return adv;
    return (cp < 0x80) ? (px_size / 2) : px_size;
}

int font_measure_width(const char *utf8_text, int px_size)
{
    if (!utf8_text) return 0;
    int w = 0;
    const char *p = utf8_text;
    while (*p) {
        uint32_t cp = next_utf8_cp(&p);
        if (cp == '\n' || cp == '\r') break;
        w += measure_cp_width(cp, px_size);
    }
    return w;
}

int font_draw_text_clipped(int x, int y, int max_w, const char *utf8_text, int px_size, uint32_t color)
{
    if (!utf8_text || max_w <= 0) return 0;
    int cur_x = x;
    const char *p = utf8_text;
    while (*p) {
        uint32_t cp = next_utf8_cp(&p);
        if (cp == '\r') continue;
        if (cp == '\n') break;
        int w = measure_cp_width(cp, px_size);
        if ((cur_x - x) + w > max_w) break;
        cur_x += draw_glyph_cp(cur_x, y, cp, px_size, color);
    }
    return cur_x - x;
}

int font_draw_text(int x, int y, const char *utf8_text, int px_size, uint32_t color)
{
    return font_draw_text_clipped(x, y, 2000, utf8_text, px_size, color);
}

int font_draw_wrapped(int x, int y, int max_w, int max_h, int line_gap,
                      const char *utf8_text, int px_size, uint32_t color,
                      int scroll_lines, int *out_total_lines)
{
    if (!utf8_text || max_w <= px_size || max_h <= px_size) {
        if (out_total_lines) *out_total_lines = 0;
        return 0;
    }

    int line_h = ((px_size >= 20 && g_f24.data) ? 24 : 16) + line_gap;
    int max_vis_lines = max_h / line_h;
    if (max_vis_lines < 1) max_vis_lines = 1;

    /* Pass 1: count lines and draw visible lines simultaneously */
    int line_idx = 0;
    int drawn_lines = 0;
    int cur_x = 0;
    const char *p = utf8_text;

    while (*p) {
        uint32_t cp = next_utf8_cp(&p);
        if (cp == '\r') continue;
        if (cp == '\n') {
            line_idx++;
            cur_x = 0;
            continue;
        }
        int adv = measure_cp_width(cp, px_size);
        if (cur_x + adv > max_w && cur_x > 0) {
            line_idx++;
            cur_x = 0;
        }
        int vis_row = line_idx - scroll_lines;
        if (vis_row >= 0 && vis_row < max_vis_lines) {
            draw_glyph_cp(x + cur_x, y + vis_row * line_h, cp, px_size, color);
            if (vis_row + 1 > drawn_lines) drawn_lines = vis_row + 1;
        }
        cur_x += adv;
    }
    int total_lines = line_idx + 1;
    if (out_total_lines) *out_total_lines = total_lines;
    return drawn_lines;
}

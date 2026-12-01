#ifndef LCD_GFX_H
#define LCD_GFX_H

#include "common.h"

int gfx_init(int headless);
void gfx_cleanup(void);
int gfx_is_hw_connected(void);

uint32_t *gfx_backbuffer(void);
void gfx_flush(void);

ThemePalette gfx_get_palette(ThemeMode mode);
uint32_t gfx_lerp_color(uint32_t c0, uint32_t c1, uint8_t t);

void gfx_clear(uint32_t color);
void gfx_put_pixel(int x, int y, uint32_t color);
void gfx_blend_pixel(int x, int y, uint32_t color, uint8_t alpha);
void gfx_fill_rect(int x, int y, int w, int h, uint32_t color);
void gfx_draw_rect(int x, int y, int w, int h, uint32_t color);
void gfx_fill_round_rect(int x, int y, int w, int h, int r, uint32_t color);
void gfx_draw_round_rect(int x, int y, int w, int h, int r, uint32_t color);
void gfx_draw_line(int x0, int y0, int x1, int y1, uint32_t color);
void gfx_fill_circle(int cx, int cy, int r, uint32_t color);

/* 旗舰级 UI 2D 渐变 / 玻璃拟态 / 阴影 / 矢量图标 / 专辑封面原语 */
void gfx_fill_vgrad(int x, int y, int w, int h, uint32_t c_top, uint32_t c_bot);
void gfx_fill_hgrad(int x, int y, int w, int h, uint32_t c_left, uint32_t c_right);
void gfx_fill_round_rect_grad(int x, int y, int w, int h, int r, uint32_t c_top, uint32_t c_bot, int top_sheen);
void gfx_fill_round_rect_alpha(int x, int y, int w, int h, int r, uint32_t color, uint8_t alpha);
void gfx_draw_soft_shadow(int x, int y, int w, int h, int r, int spread, uint8_t max_alpha);
void gfx_draw_radial_glow(int cx, int cy, int radius, uint32_t color, uint8_t max_alpha);
void gfx_draw_ring(int cx, int cy, int r_out, int r_in, uint32_t color);
void gfx_fill_circle_alpha(int cx, int cy, int r, uint32_t color, uint8_t alpha);
void gfx_draw_icon(GfxIcon icon, int cx, int cy, int sz, uint32_t color);
void gfx_draw_album_art(int x, int y, int w, int h, int r, int track_idx, const char *genre);
void gfx_blit_rgb_rect(int dst_x, int dst_y, int w, int h, const uint32_t *rgb_pixels);

int gfx_draw_bmp_full(const char *bmp_path);
int gfx_draw_bmp_rect(const char *bmp_path, int dst_x, int dst_y, int dst_w, int dst_h);
int gfx_save_bmp(const char *bmp_path);

#endif /* LCD_GFX_H */

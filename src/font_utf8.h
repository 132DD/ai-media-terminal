#ifndef FONT_UTF8_H
#define FONT_UTF8_H

#include <stdint.h>

int font_init(const char *font16_path, const char *font24_path);
void font_cleanup(void);

int font_draw_text(int x, int y, const char *utf8_text, int px_size, uint32_t color);
int font_draw_text_clipped(int x, int y, int max_w, const char *utf8_text, int px_size, uint32_t color);
int font_measure_width(const char *utf8_text, int px_size);

/* 自动换行、支持垂直滚动的中文长文本渲染 */
int font_draw_wrapped(int x, int y, int max_w, int max_h, int line_gap,
                      const char *utf8_text, int px_size, uint32_t color,
                      int scroll_lines, int *out_total_lines);

#endif /* FONT_UTF8_H */

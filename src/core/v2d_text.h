#ifndef V2D_TEXT_H
#define V2D_TEXT_H

#include "raylib.h"
#include "v2d_font.h"

int v2d__text_line_spacing(void);
Vector2 v2d_text_measure_data(const V2dFontData *fd, const char *text, float font_size,
                              float spacing);
int v2d_text_draw_data(const V2dFontData *fd, const char *text, float x, float y,
                       float font_size, float spacing, Color tint, uint8_t blend);
int v2d_text_draw_glyph_data(const V2dFontData *fd, int glyph_index, float x, float y,
                             float font_size, Color tint, uint8_t blend);

#endif /* V2D_TEXT_H */

#pragma once
#include <cstdint>

struct AAGlyph { uint32_t offset; uint8_t width; uint8_t height; int8_t x_off; uint8_t advance; int8_t y_off; };
struct AAFont { uint8_t first_char; uint8_t last_char; uint8_t ascent; uint8_t descent; uint8_t line_height; const AAGlyph* glyphs; const uint8_t* bitmap; };

extern const AAFont font_read_sm;
extern const AAFont font_read_sm_it;
extern const AAFont font_read_md;
extern const AAFont font_read_md_it;
extern const AAFont font_read_lg;
extern const AAFont font_read_lg_it;
extern const AAFont font_read_xl;
extern const AAFont font_read_xl_it;
extern const AAFont font_sup_sm;
extern const AAFont font_sup_lg;
extern const AAFont font_ui_sm;
extern const AAFont font_ui_md;
extern const AAFont font_ui_lg;
extern const AAFont font_title;

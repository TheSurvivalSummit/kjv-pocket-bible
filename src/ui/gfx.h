#pragma once
#include <cstdint>
#include <string>
#include "../fonts/aa_fonts.h"

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    constexpr Rect() = default;
    constexpr Rect(int x_, int y_, int w_, int h_) : x(x_), y(y_), w(w_), h(h_) {}
    bool contains(int px, int py) const {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
};

enum class IconId : uint8_t {
    Home,
    Back,
    Forward,
    Search,
    Bookmark,
    BookmarkFilled,
    Sun,
    Settings,
    Book,
    Plan,
    Cross,
    OpenBible,
    History,
    Check,
    Power
};

class Gfx {
public:
    Gfx(uint16_t* fb, int w, int h) : fb_(fb), w_(w), h_(h) {}

    int width() const { return w_; }
    int height() const { return h_; }

    void clear(uint16_t color);
    void setPixel(int x, int y, uint16_t color);
    void blendPixel(int x, int y, uint16_t color, uint8_t alpha4); // alpha4: 0..15

    void fillRect(int x, int y, int w, int h, uint16_t color);
    void drawRect(int x, int y, int w, int h, uint16_t color);
    void fillRoundRect(int x, int y, int w, int h, int r, uint16_t color);
    void drawRoundRect(int x, int y, int w, int h, int r, uint16_t color);
    void drawHLine(int x, int y, int w, uint16_t color);
    void drawVLine(int x, int y, int h, uint16_t color);
    void fillCircle(int cx, int cy, int r, uint16_t color);
    void drawCircle(int cx, int cy, int r, uint16_t color);

    // 4-bit Anti-Aliased Proportional Text
    int textWidth(const AAFont& font, const char* str, int max_chars = -1) const;
    int drawChar(const AAFont& font, int x, int baseline_y, char c, uint16_t color);
    int drawText(const AAFont& font, int x, int y_top, const char* str, uint16_t color, int max_w = 0);
    void drawTextCentered(const AAFont& font, const Rect& box, const char* str, uint16_t color);
    void drawTextRight(const AAFont& font, int right_x, int y_top, const char* str, uint16_t color);

    // Vector icons (crisp, monochrome, centered in box)
    void drawIcon(IconId icon, int cx, int cy, int size, uint16_t color);

    // High-level church-friendly button helper
    void drawButton(const Rect& r, const char* label, const AAFont& font,
                    uint16_t bg, uint16_t border, uint16_t fg, bool pressed = false,
                    uint16_t press_bg = 0, int radius = 10);

    static uint16_t blend565(uint16_t bg, uint16_t fg, uint8_t alpha4);

private:
    uint16_t* fb_;
    int w_;
    int h_;
};

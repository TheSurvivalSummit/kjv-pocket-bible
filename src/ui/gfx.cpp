#include "gfx.h"
#include <algorithm>
#include <cmath>
#include <cstring>

uint16_t Gfx::blend565(uint16_t bg, uint16_t fg, uint8_t a) {
    if (a == 0) return bg;
    if (a >= 15) return fg;
    uint32_t inv = 15 - a;
    uint32_t rb = (((fg >> 11) & 0x1F) * a + ((bg >> 11) & 0x1F) * inv + 7) / 15;
    uint32_t gb = (((fg >> 5)  & 0x3F) * a + ((bg >> 5)  & 0x3F) * inv + 7) / 15;
    uint32_t bb = ((fg & 0x1F)         * a + (bg & 0x1F)         * inv + 7) / 15;
    return (uint16_t)((rb << 11) | (gb << 5) | bb);
}

void Gfx::clear(uint16_t color) {
    int n = w_ * h_;
    for (int i = 0; i < n; ++i) fb_[i] = color;
}

void Gfx::setPixel(int x, int y, uint16_t color) {
    if ((unsigned)x < (unsigned)w_ && (unsigned)y < (unsigned)h_) {
        fb_[y * w_ + x] = color;
    }
}

void Gfx::blendPixel(int x, int y, uint16_t color, uint8_t alpha4) {
    if ((unsigned)x < (unsigned)w_ && (unsigned)y < (unsigned)h_) {
        uint16_t& dst = fb_[y * w_ + x];
        dst = blend565(dst, color, alpha4);
    }
}

void Gfx::fillRect(int x, int y, int w, int h, uint16_t color) {
    int x0 = std::max(0, x);
    int y0 = std::max(0, y);
    int x1 = std::min(w_, x + w);
    int y1 = std::min(h_, y + h);
    for (int py = y0; py < y1; ++py) {
        uint16_t* row = fb_ + py * w_;
        for (int px = x0; px < x1; ++px) row[px] = color;
    }
}

void Gfx::drawHLine(int x, int y, int w, uint16_t color) {
    fillRect(x, y, w, 1, color);
}

void Gfx::drawVLine(int x, int y, int h, uint16_t color) {
    fillRect(x, y, 1, h, color);
}

void Gfx::drawRect(int x, int y, int w, int h, uint16_t color) {
    drawHLine(x, y, w, color);
    drawHLine(x, y + h - 1, w, color);
    drawVLine(x, y, h, color);
    drawVLine(x + w - 1, y, h, color);
}

void Gfx::fillCircle(int cx, int cy, int r, uint16_t color) {
    int r2 = r * r;
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r2) setPixel(cx + dx, cy + dy, color);
        }
    }
}

void Gfx::drawCircle(int cx, int cy, int r, uint16_t color) {
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        setPixel(cx + x, cy + y, color); setPixel(cx + y, cy + x, color);
        setPixel(cx - y, cy + x, color); setPixel(cx - x, cy + y, color);
        setPixel(cx - x, cy - y, color); setPixel(cx - y, cy - x, color);
        setPixel(cx + y, cy - x, color); setPixel(cx + x, cy - y, color);
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x + 1); }
    }
}

void Gfx::fillRoundRect(int x, int y, int w, int h, int r, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w / 2, h / 2));
    if (r <= 0) { fillRect(x, y, w, h, color); return; }

    fillRect(x + r, y, w - 2 * r, h, color);
    fillRect(x, y + r, r, h - 2 * r, color);
    fillRect(x + w - r, y + r, r, h - 2 * r, color);

    int r2 = r * r;
    for (int dy = 0; dy < r; ++dy) {
        for (int dx = 0; dx < r; ++dx) {
            int cx = r - 1 - dx;
            int cy = r - 1 - dy;
            if (cx * cx + cy * cy <= r2) {
                setPixel(x + dx, y + dy, color);
                setPixel(x + w - 1 - dx, y + dy, color);
                setPixel(x + dx, y + h - 1 - dy, color);
                setPixel(x + w - 1 - dx, y + h - 1 - dy, color);
            }
        }
    }
}

void Gfx::drawRoundRect(int x, int y, int w, int h, int r, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w / 2, h / 2));
    if (r <= 0) { drawRect(x, y, w, h, color); return; }

    drawHLine(x + r, y, w - 2 * r, color);
    drawHLine(x + r, y + h - 1, w - 2 * r, color);
    drawVLine(x, y + r, h - 2 * r, color);
    drawVLine(x + w - 1, y + r, h - 2 * r, color);

    int cx1 = x + r, cx2 = x + w - 1 - r;
    int cy1 = y + r, cy2 = y + h - 1 - r;
    int px = r, py = 0, err = 1 - r;
    while (px >= py) {
        setPixel(cx1 - px, cy1 - py, color); setPixel(cx1 - py, cy1 - px, color);
        setPixel(cx2 + px, cy1 - py, color); setPixel(cx2 + py, cy1 - px, color);
        setPixel(cx1 - px, cy2 + py, color); setPixel(cx1 - py, cy2 + px, color);
        setPixel(cx2 + px, cy2 + py, color); setPixel(cx2 + py, cy2 + px, color);
        py++;
        if (err < 0) err += 2 * py + 1;
        else { px--; err += 2 * (py - px + 1); }
    }
}

int Gfx::textWidth(const AAFont& font, const char* str, int max_chars) const {
    if (!str) return 0;
    int w = 0;
    int cnt = 0;
    for (const unsigned char* p = (const unsigned char*)str; *p; ++p) {
        if (max_chars >= 0 && cnt >= max_chars) break;
        if (*p >= font.first_char && *p <= font.last_char) {
            w += font.glyphs[*p - font.first_char].advance;
        }
        cnt++;
    }
    return w;
}

int Gfx::drawChar(const AAFont& font, int x, int baseline_y, char ch, uint16_t color) {
    unsigned char uc = (unsigned char)ch;
    if (uc < font.first_char || uc > font.last_char) return 0;
    const AAGlyph& g = font.glyphs[uc - font.first_char];
    if (g.width > 0 && g.height > 0) {
        int gx0 = x + g.x_off;
        int gy0 = baseline_y + g.y_off;
        const uint8_t* bmp = font.bitmap + g.offset;
        int idx = 0;
        for (int row = 0; row < g.height; ++row) {
            int py = gy0 + row;
            for (int col = 0; col < g.width; ++col) {
                uint8_t byte = bmp[idx >> 1];
                uint8_t a = (idx & 1) ? (byte & 0x0F) : (byte >> 4);
                if (a > 0) blendPixel(gx0 + col, py, color, a);
                idx++;
            }
        }
    }
    return g.advance;
}

int Gfx::drawText(const AAFont& font, int x, int y_top, const char* str, uint16_t color, int max_w) {
    if (!str) return x;
    int pen = x;
    int baseline = y_top + font.ascent;
    int ellipsis_w = (max_w > 0) ? textWidth(font, "...") : 0;
    for (const char* p = str; *p; ++p) {
        unsigned char uc = (unsigned char)*p;
        if (uc < font.first_char || uc > font.last_char) continue;
        int adv = font.glyphs[uc - font.first_char].advance;
        if (max_w > 0 && pen - x + adv + (*(p + 1) ? ellipsis_w : 0) > max_w) {
            for (const char* e = "..."; *e; ++e) {
                pen += drawChar(font, pen, baseline, *e, color);
            }
            break;
        }
        pen += drawChar(font, pen, baseline, *p, color);
    }
    return pen;
}

void Gfx::drawTextCentered(const AAFont& font, const Rect& box, const char* str, uint16_t color) {
    if (!str) return;
    int tw = textWidth(font, str);
    int max_w = box.w - 8;
    int x = (tw <= max_w) ? (box.x + (box.w - tw) / 2) : (box.x + 4);
    int y = box.y + (box.h - (font.ascent + font.descent)) / 2;
    drawText(font, x, y, str, color, tw > max_w ? max_w : 0);
}

void Gfx::drawTextRight(const AAFont& font, int right_x, int y_top, const char* str, uint16_t color) {
    int tw = textWidth(font, str);
    drawText(font, right_x - tw, y_top, str, color);
}

void Gfx::drawIcon(IconId icon, int cx, int cy, int s, uint16_t color) {
    int hs = s / 2;
    switch (icon) {
        case IconId::Home: {
            // Clean house roof + walls
            for (int i = 0; i <= hs; ++i) {
                fillRect(cx - i, cy - hs + i, 2, 2, color);
                fillRect(cx + i - 1, cy - hs + i, 2, 2, color);
            }
            fillRect(cx - hs + 3, cy, 2, hs, color);
            fillRect(cx + hs - 5, cy, 2, hs, color);
            fillRect(cx - hs + 3, cy + hs - 2, s - 6, 2, color);
            fillRect(cx - 2, cy + 3, 5, hs - 4, color);
            break;
        }
        case IconId::Back: {
            // Crisp left chevron
            for (int i = 0; i < hs; ++i) {
                fillRect(cx - hs / 2 + i, cy - i, 3, 2, color);
                fillRect(cx - hs / 2 + i, cy + i - 1, 3, 2, color);
            }
            break;
        }
        case IconId::Forward: {
            for (int i = 0; i < hs; ++i) {
                fillRect(cx + hs / 2 - i - 2, cy - i, 3, 2, color);
                fillRect(cx + hs / 2 - i - 2, cy + i - 1, 3, 2, color);
            }
            break;
        }
        case IconId::Search: {
            int r = hs - 3;
            drawCircle(cx - 2, cy - 2, r, color);
            drawCircle(cx - 2, cy - 2, r - 1, color);
            for (int i = 0; i < 6; ++i) {
                fillRect(cx - 2 + r - 1 + i, cy - 2 + r - 1 + i, 2, 2, color);
            }
            break;
        }
        case IconId::Bookmark:
        case IconId::BookmarkFilled: {
            int w = (s * 3) / 5;
            int x0 = cx - w / 2, y0 = cy - hs + 1;
            if (icon == IconId::BookmarkFilled) {
                fillRect(x0, y0, w, s - 5, color);
                for (int i = 0; i < w / 2; ++i) {
                    fillRect(x0, y0 + s - 5 + i, w / 2 - i, 1, color);
                    fillRect(x0 + w / 2 + i, y0 + s - 5 + i, w / 2 - i, 1, color);
                }
            } else {
                drawHLine(x0, y0, w, color); drawHLine(x0, y0 + 1, w, color);
                drawVLine(x0, y0, s - 2, color); drawVLine(x0 + 1, y0, s - 2, color);
                drawVLine(x0 + w - 1, y0, s - 2, color); drawVLine(x0 + w - 2, y0, s - 2, color);
                for (int i = 0; i < w / 2; ++i) {
                    fillRect(x0 + i, y0 + s - 2 - i, 2, 2, color);
                    fillRect(x0 + w - 2 - i, y0 + s - 2 - i, 2, 2, color);
                }
            }
            break;
        }
        case IconId::Sun: {
            fillCircle(cx, cy, hs / 2 - 1, color);
            int r1 = hs / 2 + 2, r2 = hs;
            drawVLine(cx, cy - r2, r2 - r1, color);
            drawVLine(cx, cy + r1, r2 - r1, color);
            drawHLine(cx - r2, cy, r2 - r1, color);
            drawHLine(cx + r1, cy, r2 - r1, color);
            int d1 = (r1 * 7) / 10, d2 = (r2 * 7) / 10;
            for (int d = d1; d <= d2; ++d) {
                setPixel(cx - d, cy - d, color); setPixel(cx + d, cy - d, color);
                setPixel(cx - d, cy + d, color); setPixel(cx + d, cy + d, color);
            }
            break;
        }
        case IconId::Settings: {
            int r = hs - 3;
            drawCircle(cx, cy, r, color);
            drawCircle(cx, cy, r - 1, color);
            drawCircle(cx, cy, r / 2, color);
            fillRect(cx - 1, cy - hs, 3, 3, color);
            fillRect(cx - 1, cy + hs - 2, 3, 3, color);
            fillRect(cx - hs, cy - 1, 3, 3, color);
            fillRect(cx + hs - 2, cy - 1, 3, 3, color);
            break;
        }
        case IconId::Cross: {
            // Reverent Latin cross
            int bar_w = std::max(3, s / 8);
            fillRect(cx - bar_w / 2, cy - hs, bar_w, s, color);
            fillRect(cx - (hs * 2) / 3, cy - hs / 3, (s * 2) / 3, bar_w, color);
            break;
        }
        case IconId::OpenBible: {
            // Elegant open book emblem
            int bw = s, bh = (s * 2) / 3;
            int x0 = cx - bw / 2, y0 = cy - bh / 2;
            drawRoundRect(x0, y0, bw / 2 + 1, bh, 3, color);
            drawRoundRect(x0 + 1, y0 + 1, bw / 2 - 1, bh - 2, 2, color);
            drawRoundRect(cx, y0, bw / 2, bh, 3, color);
            drawRoundRect(cx + 1, y0 + 1, bw / 2 - 2, bh - 2, 2, color);
            // Subtle page lines
            for (int ly = y0 + 6; ly < y0 + bh - 5; ly += 5) {
                drawHLine(x0 + 5, ly, bw / 2 - 9, color);
                drawHLine(cx + 4, ly, bw / 2 - 9, color);
            }
            break;
        }
        case IconId::Book:
        case IconId::Plan: {
            int bw = (s * 3) / 4, bh = s - 2;
            int x0 = cx - bw / 2, y0 = cy - bh / 2;
            drawRoundRect(x0, y0, bw, bh, 3, color);
            drawVLine(x0 + 4, y0, bh, color);
            drawHLine(x0 + 7, y0 + bh / 3, bw - 10, color);
            drawHLine(x0 + 7, y0 + (bh * 2) / 3, bw - 10, color);
            break;
        }
        case IconId::History: {
            drawCircle(cx, cy, hs - 2, color);
            drawVLine(cx, cy - hs / 2, hs / 2 + 1, color);
            drawHLine(cx, cy, hs / 2 - 1, color);
            break;
        }
        case IconId::Power: {
            int r = hs - 2;
            drawCircle(cx, cy + 1, r, color);
            drawCircle(cx, cy + 1, r - 1, color);
            // Open gap at top of ring for the vertical power stem
            // (We draw the stem cleanly over the top; background clearing isn't needed for a crisp symbol)
            fillRect(cx - 1, cy - hs, 3, hs + 1, color);
            break;
        }
        case IconId::Check: {
            for (int i = 0; i < hs / 2; ++i) {
                fillRect(cx - hs / 2 + i, cy + i, 2, 2, color);
            }
            for (int i = 0; i < hs; ++i) {
                fillRect(cx + i, cy + hs / 2 - i, 2, 2, color);
            }
            break;
        }
    }
}

void Gfx::drawButton(const Rect& r, const char* label, const AAFont& font,
                     uint16_t bg, uint16_t border, uint16_t fg, bool pressed,
                     uint16_t press_bg, int radius) {
    uint16_t fill = (pressed && press_bg != 0) ? press_bg : bg;
    fillRoundRect(r.x, r.y, r.w, r.h, radius, fill);
    drawRoundRect(r.x, r.y, r.w, r.h, radius, border);
    drawTextCentered(font, r, label, fg);
}

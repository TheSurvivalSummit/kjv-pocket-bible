#pragma once
#include <cstdint>
#include "../core/user_data.h"

static constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

struct ThemeColors {
    uint16_t bg;
    uint16_t surface;
    uint16_t surface_alt;
    uint16_t surface_press;
    uint16_t border;
    uint16_t text;
    uint16_t text_muted;
    uint16_t verse_num;
    uint16_t red_letter;
    uint16_t accent;
    uint16_t accent_text;
    uint16_t jump_band;     // highlight band for "Follow the Pastor" target verse
    uint16_t hl_gold;
    uint16_t hl_sage;
    uint16_t hl_sky;
    uint16_t hl_rose;
    uint16_t search_match;
};

inline ThemeColors getTheme(ThemeId id) {
    switch (id) {
        case ThemeId::Day:
            return {
                rgb565(250, 246, 238), // bg: warm paper #FAF6EE
                rgb565(255, 253, 249), // surface: crisp ivory card
                rgb565(239, 233, 221), // surface_alt: soft linen
                rgb565(222, 212, 194), // surface_press
                rgb565(214, 204, 188), // border
                rgb565(31,  27,  22),  // text: deep charcoal ink
                rgb565(112, 102, 90),  // text_muted
                rgb565(155, 118, 52),  // verse_num: antique gold
                rgb565(158, 34,  34),  // red_letter: reverent crimson
                rgb565(138, 96,  24),  // accent: deep antique gold
                rgb565(255, 253, 248), // accent_text
                rgb565(252, 236, 186), // jump_band: warm sunlit gold
                rgb565(252, 238, 178), // hl_gold
                rgb565(214, 236, 212), // hl_sage
                rgb565(212, 230, 246), // hl_sky
                rgb565(248, 218, 222), // hl_rose
                rgb565(255, 228, 148), // search_match
            };
        case ThemeId::Sepia:
            return {
                rgb565(239, 228, 206), // bg: sanctuary parchment #EFE4CE
                rgb565(246, 238, 222), // surface
                rgb565(225, 211, 186), // surface_alt
                rgb565(207, 190, 160), // surface_press
                rgb565(196, 179, 150), // border
                rgb565(44,  34,  23),  // text: dark umber
                rgb565(118, 99,  76),  // text_muted
                rgb565(148, 104, 34),  // verse_num: warm bronze
                rgb565(146, 36,  36),  // red_letter: muted crimson
                rgb565(128, 84,  22),  // accent: rich bronze
                rgb565(250, 244, 232), // accent_text
                rgb565(242, 216, 150), // jump_band: warm amber band
                rgb565(244, 220, 146), // hl_gold
                rgb565(198, 218, 188), // hl_sage
                rgb565(196, 212, 224), // hl_sky
                rgb565(234, 198, 196), // hl_rose
                rgb565(242, 212, 130), // search_match
            };
        case ThemeId::Night:
        default:
            return {
                rgb565(11,  13,  16),  // bg: true dark sanctuary #0B0D10
                rgb565(24,  28,  34),  // surface: soft slate card
                rgb565(34,  40,  48),  // surface_alt
                rgb565(52,  60,  72),  // surface_press
                rgb565(56,  64,  76),  // border
                rgb565(218, 214, 206), // text: soft warm off-white (low glare!)
                rgb565(140, 146, 156), // text_muted
                rgb565(202, 166, 94),  // verse_num: gentle gold
                rgb565(224, 98,  92),  // red_letter: soft coral crimson
                rgb565(196, 156, 78),  // accent: warm gold
                rgb565(14,  16,  20),  // accent_text
                rgb565(58,  48,  24),  // jump_band: subtle golden glow
                rgb565(64,  52,  22),  // hl_gold
                rgb565(28,  54,  36),  // hl_sage
                rgb565(26,  46,  66),  // hl_sky
                rgb565(66,  32,  38),  // hl_rose
                rgb565(84,  66,  26),  // search_match
            };
    }
}

inline uint16_t highlightBgColor(const ThemeColors& t, HighlightColor c) {
    switch (c) {
        case HighlightColor::Gold: return t.hl_gold;
        case HighlightColor::Sage: return t.hl_sage;
        case HighlightColor::Sky:  return t.hl_sky;
        case HighlightColor::Rose: return t.hl_rose;
        default: return t.bg;
    }
}

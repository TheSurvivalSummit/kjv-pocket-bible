#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "bible_data.h"
#include "../platform/hal.h"

enum class ThemeId : uint8_t {
    Day = 0,
    Sepia = 1,
    Night = 2
};

enum class HighlightColor : uint8_t {
    None = 0,
    Gold = 1,
    Sage = 2,
    Sky  = 3,
    Rose = 4
};

struct UserSettings {
    ThemeId theme = ThemeId::Sepia;   // Warm low-glare parchment great for church!
    uint8_t font_size = 2;            // 0=Small, 1=Medium, 2=Large (DEFAULT), 3=X-Large
    bool red_letter = true;
    bool landscape = false;           // Portrait 320x480 default (pocket Bible + native ST77922)
    uint8_t brightness = 70;          // 10..100%
    uint8_t auto_dim_sec = 45;        // 0=Off, 30, 45, 60
    uint16_t sleep_sec = 180;         // 0=Never, 60, 180, 300
};

struct VerseNote {
    BibleRef ref;
    std::string text;
};

struct HighlightEntry {
    BibleRef ref;
    HighlightColor color;
};

class UserData {
public:
    UserSettings settings;
    BibleRef last_pos = {18, 23, 1}; // Default start: Psalm 23:1
    uint16_t plan_day = 1;           // 1..365
    uint8_t plan_done[46] = {0};     // 365-bit bitset

    std::vector<BibleRef> bookmarks;
    std::vector<HighlightEntry> highlights;
    std::vector<VerseNote> notes;
    std::vector<BibleRef> history;   // Recent jumps (newest at back, max 12)
    int history_cursor = -1;

    bool load(HAL& hal, const char* path = "/kjv/user_state.dat");
    bool save(HAL& hal, const char* path = "/kjv/user_state.dat") const;

    bool isBookmarked(const BibleRef& ref) const;
    void toggleBookmark(const BibleRef& ref);

    HighlightColor getHighlight(const BibleRef& ref) const;
    void setHighlight(const BibleRef& ref, HighlightColor color);

    std::string getNote(const BibleRef& ref) const;
    void setNote(const BibleRef& ref, const std::string& text);

    void pushHistory(const BibleRef& ref);
    bool canGoBack() const;
    bool canGoForward() const;
    BibleRef goBack();
    BibleRef goForward();

    bool isPlanDayDone(uint16_t day) const;
    void togglePlanDay(uint16_t day);
    uint16_t planCompletedCount() const;
};

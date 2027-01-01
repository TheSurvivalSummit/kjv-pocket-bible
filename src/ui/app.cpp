#include "app.h"
#include "../config.h"
#include "plan_layout.h"
#include "../core/ref_parser.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifdef ARDUINO
#include <Arduino.h>
#endif

// Button ID ranges
enum BtnId {
    BTN_NONE = 0,
    BTN_BACK = 1,
    BTN_HOME = 2,
    BTN_BRIGHTNESS = 3,
    BTN_RETRY_SD = 4,

    // Home
    BTN_HOME_CONTINUE = 10,
    BTN_HOME_GOTO = 11,
    BTN_HOME_VOTD = 12,
    BTN_HOME_SEARCH = 13,
    BTN_HOME_BOOKMARKS = 14,
    BTN_HOME_PLAN = 15,
    BTN_HOME_SETTINGS = 16,
    BTN_HOME_POWER_OFF = 17,
    BTN_HOME_RECENT_0 = 20, // +0..2

    // Book / Chapter / Verse grids
    BTN_TAB_OT = 30,
    BTN_TAB_NT = 31,
    BTN_OPEN_TYPEREF = 32,
    BTN_GRID_PREV = 33,
    BTN_GRID_NEXT = 34,
    BTN_CH_START = 35,
    BTN_BOOK_BASE = 100,    // +book_idx (0..65)
    BTN_CH_BASE = 200,      // +ch_num (1..150)
    BTN_VS_BASE = 400,      // +v_num (1..176)

    // Reading view
    BTN_READ_TITLE = 600,
    BTN_READ_PREV = 601,
    BTN_READ_NEXT = 602,
    BTN_READ_FONT_DEC = 603,
    BTN_READ_FONT_INC = 604,
    BTN_READ_HIST_BACK = 605,
    BTN_READ_HIST_FWD = 606,
    BTN_READ_BR_SLIDER = 610,
    BTN_READ_TH_DAY = 611,
    BTN_READ_TH_SEP = 612,
    BTN_READ_TH_NGT = 613,
    BTN_READ_BR_CLOSE = 614,
    BTN_VA_BOOKMARK = 620,
    BTN_VA_HL_GOLD = 621,
    BTN_VA_HL_SAGE = 622,
    BTN_VA_HL_SKY = 623,
    BTN_VA_HL_ROSE = 624,
    BTN_VA_HL_NONE = 625,
    BTN_VA_NOTE = 626,
    BTN_VA_CLOSE = 627,

    // Search
    BTN_SRCH_FILTER_ALL = 700,
    BTN_SRCH_FILTER_OT  = 701,
    BTN_SRCH_FILTER_NT  = 702,
    BTN_SRCH_FILTER_BK  = 703,
    BTN_SRCH_EDIT       = 704,
    BTN_SRCH_PREV       = 705,
    BTN_SRCH_NEXT       = 706,
    BTN_SRCH_HIT_BASE   = 720, // +index

    // Bookmarks
    BTN_BM_TAB_0 = 800,
    BTN_BM_TAB_1 = 801,
    BTN_BM_TAB_2 = 802,
    BTN_BM_PREV  = 803,
    BTN_BM_NEXT  = 804,
    // Saved items live at 2000 + absolute index (up to 500 highlights), far from
    // every other range. The list is paged, so only a few are on screen at once.
    BTN_BM_ITEM_BASE = 2000, // +index

    // Plan
    BTN_PLAN_PREV_DAY = 860,
    BTN_PLAN_NEXT_DAY = 861,
    BTN_PLAN_TOGGLE_DONE = 862,
    BTN_PLAN_CH_BASE = 870, // +index on the current page
    BTN_PLAN_PAGE_PREV = 880,
    BTN_PLAN_PAGE_NEXT = 881,

    // Settings
    BTN_SET_THEME = 900,
    BTN_SET_FONT = 901,
    BTN_SET_RED = 902,
    BTN_SET_ORIENT = 903,
    BTN_SET_BRIGHT = 904,
    BTN_SET_AUTODIM = 905,
    BTN_SET_SLEEP = 906,
    BTN_SET_ABOUT = 907,
    BTN_ABOUT_UP = 908,
    BTN_ABOUT_DOWN = 909,
    BTN_SET_PAGE = 910,
    BTN_SET_POWER_OFF = 911,
    BTN_POWER_CANCEL = 912,
    BTN_POWER_CONFIRM = 913,

    // Keyboard
    BTN_KBD_GO = 950,
    BTN_KBD_BKSP = 951,
    BTN_KBD_SPACE = 952,
    BTN_KBD_MODE = 953,
    BTN_KBD_CLEAR = 954,
    BTN_KBD_QUOTE = 955,
    BTN_KBD_CHAR_BASE = 1000, // +ascii
};

#ifndef ARDUINO
bool g_kjv_skip_saved_state = false;
#endif

BibleApp::BibleApp(HAL& hal) : hal_(hal) {}

bool BibleApp::init() {
    splash_start_ms_ = hal_.millis();
    boot_ms_ = splash_start_ms_;
    last_activity_ms_ = splash_start_ms_;
    screen_ = Screen::Splash;
    dirty_ = true;

    if (!hal_.sdReady() && !hal_.sdMountAttempted()) {
        hal_.mountSD();
    }

    if (hal_.sdReady() && bible_.load(hal_)) {
        search_.load(hal_);
        extern bool g_kjv_skip_saved_state;
        if (g_kjv_skip_saved_state) {
            user_ = UserData();
#ifdef ARDUINO
            Serial.println("[KJV] repeated crash: starting with default settings, saved state ignored");
#endif
        } else {
            user_.load(hal_);
        }
        user_.last_pos = bible_.clampRef(user_.last_pos);
        hal_.setLandscape(user_.settings.landscape);
        hal_.setBrightness(user_.settings.brightness);
        loadCurrentChapter();
        sd_problem_ = "";
    } else {
        hal_.setBrightness(70);
        if (!hal_.sdReady()) sd_problem_ = std::strcmp(hal_.sdFilesystem(), "exFAT") == 0 ? "exfat" :
                                  std::strcmp(hal_.sdFilesystem(), "NTFS") == 0 ? "ntfs" :
                                  std::strcmp(hal_.sdCardType(), "none") != 0 ? "cardfail" : "nocard";
        else if (!hal_.fileExists("/kjv/kjv.bin") && !hal_.fileExists("/kjv.bin")) sd_problem_ = "nofiles";
        else sd_problem_ = "invalid";
    }

    render();
    return bible_.isLoaded();
}

static const char* screenName(Screen s) {
    switch (s) {
        case Screen::Splash: return "Splash";
        case Screen::MissingSD: return "MissingSD";
        case Screen::Home: return "Home";
        case Screen::BookGrid: return "BookGrid";
        case Screen::ChapterGrid: return "ChapterGrid";
        case Screen::VerseGrid: return "VerseGrid";
        case Screen::TypeRef: return "TypeRef";
        case Screen::Reading: return "Reading";
        case Screen::Search: return "Search";
        case Screen::Bookmarks: return "Bookmarks";
        case Screen::ReadingPlan: return "ReadingPlan";
        case Screen::Settings: return "Settings";
        case Screen::NoteEditor: return "NoteEditor";
        case Screen::About: return "About";
        case Screen::PowerOffConfirm: return "PowerOffConfirm";
        case Screen::PowerOffMessage: return "PowerOffMessage";
    }
    return "?";
}

void BibleApp::openScreen(Screen s) {
    if (s != screen_) {
        if (screen_ != Screen::Splash && screen_ != Screen::MissingSD) {
            prev_screen_ = screen_;
        }
        screen_ = s;
        show_brightness_bar_ = false;
        selected_verse_ = 0;
        pressed_btn_id_ = -1;
        dirty_ = true;
    }
}

void BibleApp::jumpTo(const BibleRef& ref, bool highlight_target, bool push_history) {
    if (!bible_.isLoaded()) return;
    BibleRef r = ref;
    if (r.book >= bible_.bookCount()) r.book = 0;
    const auto& bi = bible_.book(r.book);
    if (r.chapter < 1) r.chapter = 1;
    if (r.chapter > bi.chapter_count) r.chapter = (uint8_t)bi.chapter_count;
    const auto& ci = bible_.chapterInfo(r.book, r.chapter);
    if (r.verse < 1) r.verse = 1;
    if (r.verse > ci.verse_count) r.verse = (uint8_t)ci.verse_count;

    bool chapter_changed = (loaded_book_ != r.book || loaded_chapter_ != r.chapter || chapter_verses_.empty());
    user_.last_pos = r;
    if (push_history) user_.pushHistory(r);
    highlight_target_verse_ = highlight_target ? r.verse : 0;
    selected_verse_ = 0;
    show_brightness_bar_ = false;

    if (chapter_changed) loadCurrentChapter();
    focusVerse(r.verse);
    user_.save(hal_);
    screen_ = Screen::Reading;
    dirty_ = true;
}

void BibleApp::runSearchQuery(const std::string& q, SearchFilter f) {
    input_buf_ = q;
    search_filter_ = f;
    search_scroll_ = 0;
    search_show_kbd_ = false;
    search_res_ = search_.search(hal_, bible_, q, f, user_.last_pos.book, 60);
    screen_ = Screen::Search;
    dirty_ = true;
}

void BibleApp::setTheme(ThemeId t) {
    user_.settings.theme = t;
    user_.save(hal_);
    dirty_ = true;
}

void BibleApp::setFontSize(uint8_t sz) {
    if (sz > 3) sz = 3;
    if (user_.settings.font_size != sz) {
        uint8_t cur_v = (!pages_.empty() && page_idx_ < (int)pages_.size()) ? pages_[page_idx_].first_verse : user_.last_pos.verse;
        if (highlight_target_verse_) cur_v = highlight_target_verse_;
        user_.settings.font_size = sz;
        jump_anchor_ = cur_v;
        paginateChapter();
        goToPageForVerse(cur_v);
        user_.save(hal_);
        dirty_ = true;
    }
}

void BibleApp::setRedLetter(bool on) {
    user_.settings.red_letter = on;
    user_.save(hal_);
    dirty_ = true;
}

void BibleApp::setLandscape(bool ls) {
    if (user_.settings.landscape != ls) {
        uint8_t cur_v = (!pages_.empty() && page_idx_ < (int)pages_.size()) ? pages_[page_idx_].first_verse : user_.last_pos.verse;
        if (highlight_target_verse_) cur_v = highlight_target_verse_;
        user_.settings.landscape = ls;
        hal_.setLandscape(ls);
        jump_anchor_ = cur_v;
        paginateChapter();
        goToPageForVerse(cur_v);
        user_.save(hal_);
        dirty_ = true;
    }
}

void BibleApp::setBrightness(uint8_t pct) {
    if (pct < 10) pct = 10;
    if (pct > 100) pct = 100;
    user_.settings.brightness = pct;
    hal_.setBrightness(pct);
    dimmed_ = false;
    user_.save(hal_);
    dirty_ = true;
}

void BibleApp::toggleBrightnessOverlay(bool show) {
    show_brightness_bar_ = show;
    dirty_ = true;
}

const AAFont& BibleApp::readingFont(bool italic) const {
    switch (user_.settings.font_size) {
        case 0: return italic ? font_read_sm_it : font_read_sm;
        case 1: return italic ? font_read_md_it : font_read_md;
        case 3: return italic ? font_read_xl_it : font_read_xl;
        case 2:
        default: return italic ? font_read_lg_it : font_read_lg;
    }
}

const AAFont& BibleApp::supFont() const {
    return user_.settings.font_size >= 2 ? font_sup_lg : font_sup_sm;
}

void BibleApp::loadCurrentChapter() {
    jump_anchor_ = 0;
    chapter_verses_.clear();
    pages_.clear();
    page_idx_ = 0;
    if (!bible_.isLoaded()) return;
    bible_.loadChapter(hal_, user_.last_pos.book, user_.last_pos.chapter, chapter_verses_);
    loaded_book_ = user_.last_pos.book;
    loaded_chapter_ = user_.last_pos.chapter;
    paginateChapter();
}

void BibleApp::paginateChapter() {
    pages_.clear();
    if (chapter_verses_.empty()) return;

    const int W = hal_.width();
    const int H = hal_.height();
    const int margin_x = 14;
    const int max_w = W - margin_x * 2;
    const int top_y = 60;
    const int bot_y = H - 58;
    const int avail_h = bot_y - top_y;

    const AAFont& f_reg = readingFont(false);
    const AAFont& f_it  = readingFont(true);
    const AAFont& f_sup = supFont();
    // Comfortable sanctuary book leading (tighter than raw Crimson metrics so more verses fit cleanly)
    const int line_h = (int)((f_reg.ascent + f_reg.descent) * 1.06f) + 2;
    const int verse_gap = 6;

    Gfx meas(hal_.framebuffer(), W, H);
    std::vector<PageLine> all_lines;

    // Chapter heading line
    {
        PageLine hl;
        hl.is_heading = true;
        hl.verse_num = 0;
        hl.h = font_title.ascent + font_title.descent + 10;
        std::string title = bible_.formatRef(user_.last_pos, false);
        hl.spans.push_back({0, false, false, false, title});
        all_lines.push_back(std::move(hl));
    }

    // Flow each verse into wrapped lines
    uint32_t verse_counter = 0;
    for (const auto& v : chapter_verses_) {
        if ((++verse_counter & 15u) == 0) hal_.serviceWatchdog();
        bool in_ital = false;
        bool in_red = false;

        PageLine cur_line;
        cur_line.verse_num = v.verse;
        cur_line.h = line_h;
        int pen_x = margin_x;

        // Superscript verse number
        char vbuf[8];
        std::snprintf(vbuf, sizeof(vbuf), "%u ", (unsigned)v.verse);
        int vw = meas.textWidth(f_sup, vbuf);
        cur_line.spans.push_back({pen_x, false, false, true, vbuf});
        pen_x += vw + 2;

        // Tokenize verse into words preserving inline control codes
        size_t i = 0, n = v.text.size();
        while (i < n) {
            uint8_t c = (uint8_t)v.text[i];
            if (c == CTRL_ITAL_ON)  { in_ital = true;  ++i; continue; }
            if (c == CTRL_ITAL_OFF) { in_ital = false; ++i; continue; }
            if (c == CTRL_RED_ON)   { in_red  = true;  ++i; continue; }
            if (c == CTRL_RED_OFF)  { in_red  = false; ++i; continue; }

            // Collect one run (word + trailing spaces) with uniform style
            std::string word;
            bool run_ital = in_ital;
            bool run_red = in_red;
            while (i < n) {
                uint8_t ch = (uint8_t)v.text[i];
                if (ch < 0x20) break;
                word.push_back((char)ch);
                ++i;
                if (ch == ' ') break;
            }
            if (word.empty()) {
                // Unknown control byte: skip it so the tokenizer always advances.
                ++i;
                continue;
            }

            const AAFont& f = run_ital ? f_it : f_reg;
            // Measure without trailing space for line break decision
            std::string trimmed = word;
            while (!trimmed.empty() && trimmed.back() == ' ') trimmed.pop_back();
            int w_trim = meas.textWidth(f, trimmed.c_str());
            int w_full = meas.textWidth(f, word.c_str());

            if (pen_x > margin_x && pen_x + w_trim > margin_x + max_w) {
                all_lines.push_back(std::move(cur_line));
                cur_line = PageLine();
                cur_line.verse_num = v.verse;
                cur_line.h = line_h;
                pen_x = margin_x;
            }

            if (!cur_line.spans.empty() &&
                !cur_line.spans.back().superscript &&
                cur_line.spans.back().italic == run_ital &&
                cur_line.spans.back().red == run_red) {
                cur_line.spans.back().text += word;
            } else {
                cur_line.spans.push_back({pen_x, run_ital, run_red, false, word});
            }
            pen_x += w_full;
        }
        if (!cur_line.spans.empty()) {
            cur_line.h += verse_gap;
            all_lines.push_back(std::move(cur_line));
        }
    }

    // Group lines into pages. After a jump, one page starts just above the
    // target verse; the rest of the chapter is paginated around that page.
    auto buildPage = [&](size_t from, size_t to) -> ReaderPage {
        ReaderPage pg;
        int y = top_y;
        for (size_t i = from; i < to; ++i) {
            PageLine ln = all_lines[i];
            ln.y = y;
            if (ln.verse_num > 0) {
                if (i == from || (i == from + 1 && all_lines[from].is_heading))
                    pg.first_verse = ln.verse_num;
                pg.last_verse = ln.verse_num;
            }
            y += ln.h;
            pg.lines.push_back(std::move(ln));
        }
        return pg;
    };

    size_t focus = 0;
    if (jump_anchor_ > 0) {
        size_t target = all_lines.size();
        for (size_t i = 0; i < all_lines.size(); ++i) {
            if (!all_lines[i].is_heading && all_lines[i].verse_num == jump_anchor_) {
                target = i;
                break;
            }
        }
        if (target < all_lines.size()) {
            size_t target_end = target;
            int verse_h = 0;
            while (target_end < all_lines.size() && all_lines[target_end].verse_num == jump_anchor_) {
                verse_h += all_lines[target_end].h;
                ++target_end;
            }

            if (jump_anchor_ == 1) {
                // Keep the chapter heading when the first verse fits beneath it.
                focus = 0;
                if (all_lines[0].is_heading &&
                    all_lines[0].h + verse_h > avail_h && verse_h <= avail_h) {
                    focus = target;
                }
            } else {
                // needed unless the whole verse would otherwise be cut off.
                size_t prev_start = target;
                while (prev_start > 0 && target - prev_start < 2 &&
                       !all_lines[prev_start - 1].is_heading &&
                       all_lines[prev_start - 1].verse_num == jump_anchor_ - 1) {
                    --prev_start;
                }
                focus = target;
                if (verse_h <= avail_h) {
                    // Use as much context as fits, up to two lines of the previous verse.
                    for (size_t c = prev_start; c <= target; ++c) {
                        int context_h = 0;
                        for (size_t k = c; k < target; ++k) context_h += all_lines[k].h;
                        if (context_h + verse_h <= avail_h) {
                            focus = c;
                            break;
                        }
                    }
                }
                // Verses longer than one screen start at the very top so the
                // reader sees as much of that verse as possible.
            }
        }
    }

    // Paginate the preceding text backwards so the page before a jump is full
    // and ends exactly where the focused page begins.
    if (focus > 0) {
        size_t e = focus;
        while (e > 0) {
            size_t b = e;
            int used = 0;
            while (b > 0 && (b == e || used + all_lines[b - 1].h <= avail_h)) {
                --b;
                used += all_lines[b].h;
            }
            pages_.push_back(buildPage(b, e));
            e = b;
        }
        std::reverse(pages_.begin(), pages_.end());
    }

    size_t from = focus;
    while (from < all_lines.size()) {
        size_t to = from;
        int used = 0;
        while (to < all_lines.size() && (to == from || used + all_lines[to].h <= avail_h)) {
            used += all_lines[to].h;
            ++to;
        }

        pages_.push_back(buildPage(from, to));
        from = to;
    }
    if (page_idx_ >= (int)pages_.size()) page_idx_ = std::max(0, (int)pages_.size() - 1);
    if (jump_anchor_ > 0) {
        for (size_t i = 0; i < pages_.size(); ++i) {
            for (const auto& ln : pages_[i].lines) {
                if (ln.verse_num == jump_anchor_) { page_idx_ = (int)i; return; }
            }
        }
    }
}

void BibleApp::focusVerse(uint8_t v) {
    jump_anchor_ = v;
    paginateChapter();
}

void BibleApp::goToPageForVerse(uint8_t v) {
    for (int i = 0; i < (int)pages_.size(); ++i) {
        for (const auto& ln : pages_[i].lines) {
            if (ln.verse_num == v) {
                page_idx_ = i;
                return;
            }
        }
    }
    page_idx_ = 0;
}

void BibleApp::nextPage() {
    if (page_idx_ + 1 < (int)pages_.size()) {
        page_idx_++;
        user_.last_pos.verse = pages_[page_idx_].first_verse;
        highlight_target_verse_ = 0;
        selected_verse_ = 0;
        dirty_ = true;
    } else if (bible_.isLoaded()) {
        // Advance to next chapter seamlessly!
        uint16_t gi = bible_.globalChapterIdx(user_.last_pos.book, user_.last_pos.chapter);
        if (gi + 1 < bible_.chapterCount()) {
            const auto& nxt = bible_.chapterByGlobalIdx(gi + 1);
            jumpTo({nxt.book_idx, nxt.chapter_num, 1}, false, false);
        }
    }
}

void BibleApp::prevPage() {
    if (page_idx_ > 0) {
        page_idx_--;
        user_.last_pos.verse = pages_[page_idx_].first_verse;
        highlight_target_verse_ = 0;
        selected_verse_ = 0;
        dirty_ = true;
    } else if (bible_.isLoaded()) {
        uint16_t gi = bible_.globalChapterIdx(user_.last_pos.book, user_.last_pos.chapter);
        if (gi > 0) {
            const auto& prv = bible_.chapterByGlobalIdx(gi - 1);
            jumpTo({prv.book_idx, prv.chapter_num, 1}, false, false);
            if (!pages_.empty()) page_idx_ = (int)pages_.size() - 1;
            dirty_ = true;
        }
    }
}

void BibleApp::wakeIfNeeded() {
    last_activity_ms_ = hal_.millis();
    if (sleeping_ || dimmed_) {
        sleeping_ = false;
        dimmed_ = false;
        // Wake through the single screen-power owner, never setBrightness directly.
        hal_.applyScreenPower(ScreenPower::Awake, user_.settings.brightness);
        dirty_ = true;
    }
}

void BibleApp::tick() {
    uint32_t now = hal_.millis();

    if (power_off_pending_) {
        if ((uint32_t)(now - power_off_shown_ms_) >= 2000) {
            power_off_pending_ = false;
            hal_.enterDeepSleep();
        }
        return;
    }

#ifdef ARDUINO
    // Detect a card removed while reading, even if the current page is cached.
    // Defer the periodic SD check while a bounce window or an ignored bounce is
    // active, so a slow card read cannot push the next touch poll past the window.
    // last_sd_check_ms_ is unchanged, so the check runs on a later loop.
    const bool bounce_guard_open = release_guard_ &&
        (bounce_down_ || (uint32_t)(now - release_pending_ms_) <= kReleaseDebounceMs);
    if (bible_.isLoaded() && hal_.sdReady() && screen_ != Screen::MissingSD &&
        !bounce_guard_open &&
        (int32_t)(now - last_sd_check_ms_) >= 1500) {
        last_sd_check_ms_ = now;
        char hdr[4];
        const char* path = hal_.fileExists("/kjv/kjv.bin") ? "/kjv/kjv.bin" : "/kjv.bin";
        hal_.readFileRange(path, 0, hdr, sizeof(hdr));
    }
#endif
    if (bible_.isLoaded() && !hal_.sdReady()) {
        bible_.unload();
        chapter_verses_.clear();
        pages_.clear();
        votd_cached_ = false;
        votd_plain_.clear();
        hal_.setLandscape(false);
        sd_problem_ = "nocard";
        last_sd_retry_ms_ = now;
        openScreen(Screen::MissingSD);
        dirty_ = true;
    }

    // Auto-advance from Splash after 1.2s
    if (screen_ == Screen::Splash && (int32_t)(now - splash_start_ms_) >= 1200) {
        screen_ = bible_.isLoaded() ? Screen::Home : Screen::MissingSD;
        dirty_ = true;
    }

    // Hardware BOOT/Home button returns Home cleanly
    if (hal_.isHomeButtonPressed()) {
        wakeIfNeeded();
        if (bible_.isLoaded()) openScreen(Screen::Home);
    }

    if (screen_ == Screen::MissingSD && (int32_t)(now - last_sd_retry_ms_) >= 2000) {
        last_sd_retry_ms_ = now;
        hal_.mountSD();
        if (hal_.sdReady() && bible_.load(hal_)) {
            search_.load(hal_);
            user_.load(hal_);
            user_.last_pos = bible_.clampRef(user_.last_pos);
            loadCurrentChapter();
            sd_problem_ = "";
            openScreen(Screen::Home);
        } else if (!hal_.sdReady()) {
            sd_problem_ = std::strcmp(hal_.sdFilesystem(), "exFAT") == 0 ? "exfat" :
                                  std::strcmp(hal_.sdFilesystem(), "NTFS") == 0 ? "ntfs" :
                                  std::strcmp(hal_.sdCardType(), "none") != 0 ? "cardfail" : "nocard";
        } else if (!hal_.fileExists("/kjv/kjv.bin") && !hal_.fileExists("/kjv.bin")) {
            sd_problem_ = "nofiles";
        } else {
            sd_problem_ = "invalid";
        }
        last_sd_retry_ms_ = hal_.millis();
        dirty_ = true;
    }

    // Poll touch
    TouchEvent te = hal_.pollTouch();
    handleTouch(te.down, te.x, te.y, te.cancelled, te.up_confirmed);

    // pollTouch is an I2C read (a few ms) and a finger-down calls wakeIfNeeded(),
    // which stamps last_activity_ms_ with the clock AFTER that read. The `now`
    // sampled at the top of tick() is then earlier than last_activity_ms_, and
    // (now - last_activity_ms_) wraps to ~49 days, which looks like an idle
    // timeout and turns the backlight off while the finger is still down. The
    // next held poll wakes it, and the screen flickers for as long as it is touched.
    // Re-read the clock after the touch and SD work, and treat a stamp that is
    // still slightly ahead as zero idle.
    now = hal_.millis();
    auto elapsed_ms = [](uint32_t later, uint32_t earlier) -> uint32_t {
        int32_t d = (int32_t)(later - earlier);
        return d > 0 ? (uint32_t)d : 0u;
    };

    // Sanctuary auto-dim & screen sleep for long battery life
    uint32_t idle_sec = elapsed_ms(now, last_activity_ms_) / 1000;
    const bool grace = elapsed_ms(now, boot_ms_) < 30000;  // no dim or sleep in the first 30 s
    if (!grace && user_.settings.sleep_sec > 0 && !sleeping_ && idle_sec >= user_.settings.sleep_sec) {
        sleeping_ = true;
#ifdef ARDUINO
        Serial.printf("[KJV] idle sleep after %lu s\n", (unsigned long)idle_sec);
#endif
        // Backlight is switched by the single screen-power request at the end of tick().
        hal_.enterLightSleep();
    } else if (!grace && user_.settings.auto_dim_sec > 0 && !dimmed_ && !sleeping_ && idle_sec >= user_.settings.auto_dim_sec) {
        dimmed_ = true;
        // Applied by the single screen-power request at the end of tick().
    }

    if (hal_.takeDisplayRestored()) dirty_ = true;
    // Single owner of screen power: decide the one desired state here and send it
    // once per loop. Nothing else in the UI turns the backlight off or on behind
    // this decision, so dim, sleep, wake and the old guard cannot fight.
    if (sleeping_) {
        hal_.applyScreenPower(ScreenPower::Sleep, user_.settings.brightness);
    } else if (dimmed_) {
        hal_.applyScreenPower(ScreenPower::Dim, std::max<uint8_t>(10, user_.settings.brightness / 3));
    } else {
        hal_.applyScreenPower(ScreenPower::Awake, user_.settings.brightness);
    }
    if (dirty_) {
        render();
    }
    if (release_guard_refresh_) {
        // Start the bounce window only after the action, SD save, render and flush.
        release_guard_refresh_ = false;
        if (release_guard_) release_pending_ms_ = hal_.millis();
    }
}

void BibleApp::handleTouch(bool down, int x, int y) {
    handleTouch(down, x, y, false);
}

void BibleApp::handleTouch(bool down, int x, int y, bool cancelled) {
    handleTouch(down, x, y, cancelled, !down);
}

void BibleApp::handleTouch(bool down, int x, int y, bool cancelled, bool up_confirmed) {
    if (power_off_pending_) return;
    if (cancelled) {
        // Forced release: the finger may still be on the glass. Cancel the
        // gesture (no tap, no swipe) and ignore everything until it lifts.
        if (touch_was_down_ || pressed_btn_id_ != -1) dirty_ = true;
        touch_was_down_ = false;
        pressed_btn_id_ = -1;
        touch_suppress_ = true;
        release_guard_ = false;
        bounce_down_ = false;
        release_guard_refresh_ = false;
        return;
    }
    if (release_guard_) {
        const uint32_t now = hal_.millis();
        if (down) {
            if (bounce_down_ || (uint32_t)(now - release_pending_ms_) <= kReleaseDebounceMs) {
                // Contact returned inside the window: ignore the whole contact
                // until the finger lifts, wherever it lands and however long it lasts.
                bounce_down_ = true;
                wakeIfNeeded();
                return;
            }
            release_guard_ = false;  // a new, separate touch
        } else if (bounce_down_) {
            bounce_down_ = false;
            release_pending_ms_ = now;  // restart the quiet period
            return;
        } else if ((uint32_t)(now - release_pending_ms_) > kReleaseDebounceMs) {
            release_guard_ = false;
        }
    }
    if (touch_suppress_) {
        // A touch while suppressed still wakes a dimmed or sleeping screen.
        if (down) wakeIfNeeded();
        // Only a confirmed lift ends the suppression. While the controller is
        // failing it reports "up" even if the finger is still down.
        if (!down && up_confirmed) touch_suppress_ = false;
        return;
    }
    if (down) {
        bool was_asleep = sleeping_;
        wakeIfNeeded();
        if (was_asleep) return; // First tap wakes screen without triggering a button

        if (!touch_was_down_) {
            touch_was_down_ = true;
            touch_start_x_ = touch_cur_x_ = x;
            touch_start_y_ = touch_cur_y_ = y;
            int hit = findHit(x, y);
            if (hit != pressed_btn_id_) {
                pressed_btn_id_ = hit;
                dirty_ = true;
            }
        } else {
            touch_cur_x_ = x;
            touch_cur_y_ = y;
        }
    } else if (touch_was_down_) {
        finishTouchRelease();
    }
}

void BibleApp::finishTouchRelease() {
    if (!touch_was_down_) return;
    touch_was_down_ = false;
    // Fire on the first release sample. Guard only against the same contact
    // bouncing back afterwards; a clean tap is never delayed.
    release_guard_ = true;
    bounce_down_ = false;
    release_guard_refresh_ = true;
    release_pending_ms_ = hal_.millis();
    int dx = touch_cur_x_ - touch_start_x_;
    int dy = touch_cur_y_ - touch_start_y_;
    // Clear the pressed highlight only if one was shown. A release over empty
    // space (or a bounced contact that never highlighted a button) must not
    // force a full-screen redraw; navigation and paging set dirty_ themselves.
    if (pressed_btn_id_ != -1) dirty_ = true;
    pressed_btn_id_ = -1;

    if (screen_ == Screen::About && std::abs(dy) > 40 && std::abs(dy) > std::abs(dx)) {
        scrollAbout(dy < 0 ? 1 : -1);
    } else if (std::abs(dx) > 48 && std::abs(dx) > std::abs(dy) * 2) {
        onSwipe(dx, dy);
    } else {
        onTapRelease(touch_cur_x_, touch_cur_y_);
    }
    // The action, including any SD save, has completed.
    release_pending_ms_ = hal_.millis();
}

void BibleApp::tap(int x, int y) {
    // Synthetic gestures are separate actions and ignore the contact-bounce window.
    release_guard_ = false;
    bounce_down_ = false;
    handleTouch(true, x, y);
    if (dirty_) render();
    handleTouch(false, x, y);
    release_guard_ = false;
    release_guard_refresh_ = false;
    if (dirty_) render();
}

void BibleApp::swipe(int x0, int y0, int x1, int y1) {
    release_guard_ = false;
    bounce_down_ = false;
    handleTouch(true, x0, y0);
    handleTouch(true, x1, y1);
    handleTouch(false, x1, y1);
    release_guard_ = false;
    release_guard_refresh_ = false;
    if (dirty_) render();
}

int BibleApp::findHit(int x, int y) const {
    // Search in reverse so overlays/popups take priority
    for (int i = (int)hit_btns_.size() - 1; i >= 0; --i) {
        if (hit_btns_[i].r.contains(x, y)) return hit_btns_[i].id;
    }
    return BTN_NONE;
}

void BibleApp::onSwipe(int dx, int) {
    if (screen_ == Screen::Reading && !show_brightness_bar_) {
        if (dx < 0) nextPage();
        else prevPage();
    }
}

void BibleApp::onTapRelease(int x, int y) {
    if (screen_ == Screen::Splash) {
        screen_ = bible_.isLoaded() ? Screen::Home : Screen::MissingSD;
        dirty_ = true;
        return;
    }

    int id = findHit(x, y);
    if (id != BTN_NONE) {
        onButtonTap(id, x, y);
        return;
    }

    // Reading view: tap left/right edge to page, or tap middle on a verse to select it!
    if (screen_ == Screen::Reading) {
        if (show_brightness_bar_) {
            show_brightness_bar_ = false;
            dirty_ = true;
            return;
        }
        int W = hal_.width();
        int H = hal_.height();
        if (y > 54 && y < H - 56) {
            if (x < 46) { prevPage(); return; }
            if (x > W - 46) { nextPage(); return; }
            // Check if a verse line was tapped
            if (page_idx_ < (int)pages_.size()) {
                for (const auto& ln : pages_[page_idx_].lines) {
                    if (ln.verse_num > 0 && y >= ln.y && y < ln.y + ln.h) {
                        selected_verse_ = (selected_verse_ == ln.verse_num) ? 0 : ln.verse_num;
                        dirty_ = true;
                        return;
                    }
                }
            }
        }
    }
}

// Which screen owns a button id. Back and Home are on every screen.
static bool buttonOnScreen(Screen s, int id) {
    const bool kbd_screen = s == Screen::TypeRef || s == Screen::NoteEditor || s == Screen::Search;
    if (id == BTN_BACK || id == BTN_HOME) return true;
    if (id == BTN_RETRY_SD) return s == Screen::MissingSD;
    if (id >= BTN_HOME_CONTINUE && id <= BTN_HOME_POWER_OFF) return s == Screen::Home;
    if (id >= BTN_HOME_RECENT_0 && id < BTN_HOME_RECENT_0 + 3) return s == Screen::Home;
    if (id >= BTN_TAB_OT && id <= BTN_CH_START)
        return s == Screen::BookGrid || s == Screen::ChapterGrid || s == Screen::VerseGrid;
    if (id >= BTN_BOOK_BASE && id < BTN_BOOK_BASE + 66) return s == Screen::BookGrid;
    if (id >= BTN_CH_BASE && id < BTN_CH_BASE + 160) return s == Screen::ChapterGrid;
    if (id >= BTN_VS_BASE && id < BTN_VS_BASE + 180) return s == Screen::VerseGrid;
    if (id == BTN_BRIGHTNESS) return s == Screen::Reading;
    if (id >= BTN_READ_TITLE && id <= BTN_VA_CLOSE) return s == Screen::Reading;
    if (id >= BTN_SRCH_FILTER_ALL && id < BTN_BM_TAB_0) return s == Screen::Search;
    if (id >= BTN_BM_TAB_0 && id <= BTN_BM_NEXT) return s == Screen::Bookmarks;
    if (id >= BTN_BM_ITEM_BASE && id < BTN_BM_ITEM_BASE + 512) return s == Screen::Bookmarks;
    if (id >= BTN_PLAN_PREV_DAY && id <= BTN_PLAN_PAGE_NEXT) return s == Screen::ReadingPlan;
    if (id == BTN_SET_BRIGHT) return s == Screen::Settings;
    if (id >= BTN_SET_THEME && id <= BTN_SET_PAGE) return s == Screen::Settings || s == Screen::About;
    if (id == BTN_SET_POWER_OFF) return s == Screen::Settings;
    if (id == BTN_POWER_CANCEL || id == BTN_POWER_CONFIRM) return s == Screen::PowerOffConfirm;
    if (id >= BTN_KBD_GO && id <= BTN_KBD_QUOTE) return kbd_screen;
    if (id >= BTN_KBD_CHAR_BASE && id < BTN_KBD_CHAR_BASE + 128) return kbd_screen;
    return false;
}

void BibleApp::onButtonTap(int id, int tap_x, int) {
    dirty_ = true;
    // Every range handler only acts on its own screen, so a stray id from
    // another screen can never trigger the wrong action.
    if (!buttonOnScreen(screen_, id)) return;
    if (id == BTN_SET_ABOUT) { about_page_ = 0; openScreen(Screen::About); return; }
    if (id == BTN_ABOUT_UP) { scrollAbout(-1); return; }
    if (id == BTN_ABOUT_DOWN) { scrollAbout(1); return; }
    if (id == BTN_HOME) {
        openScreen(bible_.isLoaded() ? Screen::Home : Screen::MissingSD);
        return;
    }
    if (id == BTN_BACK) {
        switch (screen_) {
            case Screen::ChapterGrid: openScreen(Screen::BookGrid); break;
            case Screen::VerseGrid:   openScreen(Screen::ChapterGrid); break;
            case Screen::TypeRef:     openScreen(Screen::BookGrid); break;
            case Screen::NoteEditor:  openScreen(Screen::Reading); break;
            case Screen::About:           openScreen(Screen::Settings); break;
            case Screen::PowerOffConfirm: openScreen(power_off_return_screen_); break;
            default:                      openScreen(Screen::Home); break;
        }
        return;
    }
    if (id == BTN_RETRY_SD) {
        hal_.mountSD();
        if (hal_.sdReady() && bible_.load(hal_)) {
            search_.load(hal_);
            user_.load(hal_);
            user_.last_pos = bible_.clampRef(user_.last_pos);
            loadCurrentChapter();
            sd_problem_ = "";
            openScreen(Screen::Home);
        } else if (!hal_.sdReady()) {
            sd_problem_ = std::strcmp(hal_.sdFilesystem(), "exFAT") == 0 ? "exfat" :
                                  std::strcmp(hal_.sdFilesystem(), "NTFS") == 0 ? "ntfs" :
                                  std::strcmp(hal_.sdCardType(), "none") != 0 ? "cardfail" : "nocard";
        } else if (!hal_.fileExists("/kjv/kjv.bin") && !hal_.fileExists("/kjv.bin")) {
            sd_problem_ = "nofiles";
        } else {
            sd_problem_ = "invalid";
        }
        return;
    }

    // Home
    if (id == BTN_HOME_CONTINUE) { jumpTo(user_.last_pos, false, false); return; }
    if (id == BTN_HOME_GOTO)     { nav_book_page_ = 0; openScreen(Screen::BookGrid); return; }
    if (id == BTN_HOME_VOTD)     { jumpTo(getVerseOfTheDay(hal_.dayOfYear(), hal_.millis()), true, true); return; }
    if (id == BTN_HOME_SEARCH)   { search_show_kbd_ = true; openScreen(Screen::Search); return; }
    if (id == BTN_HOME_BOOKMARKS){ bm_scroll_ = 0; openScreen(Screen::Bookmarks); return; }
    if (id == BTN_HOME_PLAN)     { plan_page_ = 0; openScreen(Screen::ReadingPlan); return; }
    if (id == BTN_HOME_SETTINGS)  { settings_page_ = 0; openScreen(Screen::Settings); return; }
    if (id == BTN_HOME_POWER_OFF) { openPowerOffConfirm(Screen::Home); return; }
    if (id >= BTN_HOME_RECENT_0 && id < BTN_HOME_RECENT_0 + 3) {
        int idx = (int)user_.history.size() - 1 - (id - BTN_HOME_RECENT_0);
        if (idx >= 0 && idx < (int)user_.history.size()) {
            jumpTo(user_.history[idx], true, false);
        }
        return;
    }

    // Book / Chapter / Verse grids
    if (id == BTN_TAB_OT) { nav_testament_ = 0; nav_book_page_ = 0; return; }
    if (id == BTN_TAB_NT) { nav_testament_ = 1; nav_book_page_ = 0; return; }
    if (id == BTN_OPEN_TYPEREF) { input_buf_.clear(); kbd_digits_ = false; openScreen(Screen::TypeRef); return; }
    if (id == BTN_GRID_PREV) {
        if (screen_ == Screen::BookGrid && nav_book_page_ > 0) nav_book_page_--;
        if (screen_ == Screen::ChapterGrid && nav_ch_page_ > 0) nav_ch_page_--;
        if (screen_ == Screen::VerseGrid && nav_v_page_ > 0) nav_v_page_--;
        return;
    }
    if (id == BTN_GRID_NEXT) {
        if (screen_ == Screen::BookGrid) nav_book_page_++;
        if (screen_ == Screen::ChapterGrid) nav_ch_page_++;
        if (screen_ == Screen::VerseGrid) nav_v_page_++;
        return;
    }
    if (id == BTN_CH_START) {
        jumpTo({nav_book_, nav_chapter_, 1}, true, true);
        return;
    }
    if (id >= BTN_BOOK_BASE && id < BTN_BOOK_BASE + 66) {
        nav_book_ = (uint8_t)(id - BTN_BOOK_BASE);
        nav_ch_page_ = 0;
        if (nav_book_ >= bible_.bookCount()) nav_book_ = 0;
        if (bible_.book(nav_book_).chapter_count == 1) {
            nav_chapter_ = 1;
            nav_v_page_ = 0;
            openScreen(Screen::VerseGrid);
        } else {
            openScreen(Screen::ChapterGrid);
        }
        return;
    }
    if (id >= BTN_CH_BASE && id < BTN_CH_BASE + 160) {
        nav_chapter_ = (uint8_t)(id - BTN_CH_BASE);
        nav_v_page_ = 0;
        openScreen(Screen::VerseGrid);
        return;
    }
    if (id >= BTN_VS_BASE && id < BTN_VS_BASE + 180) {
        uint8_t v = (uint8_t)(id - BTN_VS_BASE);
        jumpTo({nav_book_, nav_chapter_, v}, true, true);
        return;
    }

    // Reading view
    if (id == BTN_READ_TITLE)    { nav_book_ = user_.last_pos.book; nav_ch_page_ = 0; openScreen(Screen::ChapterGrid); return; }
    if (id == BTN_READ_PREV)     { prevPage(); return; }
    if (id == BTN_READ_NEXT)     { nextPage(); return; }
    if (id == BTN_READ_FONT_DEC) { if (user_.settings.font_size > 0) setFontSize(user_.settings.font_size - 1); return; }
    if (id == BTN_READ_FONT_INC) { if (user_.settings.font_size < 3) setFontSize(user_.settings.font_size + 1); return; }
    if (id == BTN_READ_HIST_BACK){ if (user_.canGoBack()) jumpTo(user_.goBack(), true, false); else openScreen(Screen::Home); return; }
    if (id == BTN_BRIGHTNESS)    { show_brightness_bar_ = !show_brightness_bar_; selected_verse_ = 0; return; }
    if (id == BTN_READ_BR_CLOSE) { show_brightness_bar_ = false; return; }
    if (id == BTN_READ_TH_DAY)   { setTheme(ThemeId::Day); return; }
    if (id == BTN_READ_TH_SEP)   { setTheme(ThemeId::Sepia); return; }
    if (id == BTN_READ_TH_NGT)   { setTheme(ThemeId::Night); return; }
    if (id == BTN_READ_BR_SLIDER || id == BTN_SET_BRIGHT) {
        int W = hal_.width();
        int sx = 24, sw = W - 48;
        int pct = 10 + ((tap_x - sx) * 90) / std::max(1, sw);
        setBrightness((uint8_t)std::max(10, std::min(100, pct)));
        return;
    }

    // Verse action bar
    if (selected_verse_ > 0) {
        BibleRef vr{user_.last_pos.book, user_.last_pos.chapter, selected_verse_};
        if (id == BTN_VA_BOOKMARK) { user_.toggleBookmark(vr); user_.save(hal_); return; }
        if (id == BTN_VA_HL_GOLD)  { user_.setHighlight(vr, HighlightColor::Gold); user_.save(hal_); return; }
        if (id == BTN_VA_HL_SAGE)  { user_.setHighlight(vr, HighlightColor::Sage); user_.save(hal_); return; }
        if (id == BTN_VA_HL_SKY)   { user_.setHighlight(vr, HighlightColor::Sky);  user_.save(hal_); return; }
        if (id == BTN_VA_HL_ROSE)  { user_.setHighlight(vr, HighlightColor::Rose); user_.save(hal_); return; }
        if (id == BTN_VA_HL_NONE)  { user_.setHighlight(vr, HighlightColor::None); user_.save(hal_); return; }
        if (id == BTN_VA_NOTE)     { note_ref_ = vr; input_buf_ = user_.getNote(vr); kbd_digits_ = false; openScreen(Screen::NoteEditor); return; }
        if (id == BTN_VA_CLOSE)    { selected_verse_ = 0; return; }
    }

    // Search
    if (id == BTN_SRCH_FILTER_ALL) { runSearchQuery(input_buf_, SearchFilter::All); return; }
    if (id == BTN_SRCH_FILTER_OT)  { runSearchQuery(input_buf_, SearchFilter::OldTestament); return; }
    if (id == BTN_SRCH_FILTER_NT)  { runSearchQuery(input_buf_, SearchFilter::NewTestament); return; }
    if (id == BTN_SRCH_FILTER_BK)  { runSearchQuery(input_buf_, SearchFilter::CurrentBook); return; }
    if (id == BTN_SRCH_EDIT)       { search_show_kbd_ = true; return; }
    if (id == BTN_SRCH_PREV && search_scroll_ > 0) { search_scroll_--; return; }
    if (id == BTN_SRCH_NEXT)       { search_scroll_++; return; }
    if (id >= BTN_SRCH_HIT_BASE && id < BTN_SRCH_HIT_BASE + 60) {
        size_t hi = (size_t)(id - BTN_SRCH_HIT_BASE);
        if (hi < search_res_.hits.size()) {
            const auto& h = search_res_.hits[hi];
            jumpTo({h.book_idx, h.chapter, h.verse}, true, true);
        }
        return;
    }

    // Bookmarks
    if (id == BTN_BM_TAB_0) { bm_tab_ = 0; bm_scroll_ = 0; return; }
    if (id == BTN_BM_TAB_1) { bm_tab_ = 1; bm_scroll_ = 0; return; }
    if (id == BTN_BM_TAB_2) { bm_tab_ = 2; bm_scroll_ = 0; return; }
    if (id == BTN_BM_PREV && bm_scroll_ > 0) { bm_scroll_--; return; }
    if (id == BTN_BM_NEXT)  { bm_scroll_++; return; }
    // Saved items: 2000 + absolute index, sized for the 500-highlight maximum.
    if (screen_ == Screen::Bookmarks && id >= BTN_BM_ITEM_BASE && id < BTN_BM_ITEM_BASE + 512) {
        size_t idx = (size_t)(id - BTN_BM_ITEM_BASE);
        if (bm_tab_ == 0 && idx < user_.bookmarks.size())  jumpTo(user_.bookmarks[idx], true, true);
        if (bm_tab_ == 1 && idx < user_.highlights.size()) jumpTo(user_.highlights[idx].ref, true, true);
        if (bm_tab_ == 2 && idx < user_.notes.size())      jumpTo(user_.notes[idx].ref, true, true);
        return;
    }

    // Reading plan
    if (id == BTN_PLAN_PREV_DAY || id == BTN_PLAN_NEXT_DAY) {
        const PlanDef& def = planDef(plan_index_);
        uint16_t d = user_.plan_day;
        if (d < 1) d = 1;
        if (d > def.days) d = def.days;
        if (id == BTN_PLAN_PREV_DAY && d > 1) d--;
        if (id == BTN_PLAN_NEXT_DAY && d < def.days) d++;
        if (d != user_.plan_day) { user_.plan_day = d; user_.save(hal_); }
        plan_page_ = 0;
        return;
    }
    if (id == BTN_PLAN_PAGE_PREV) { if (plan_page_ > 0) plan_page_--; return; }
    if (id == BTN_PLAN_PAGE_NEXT) { plan_page_++; return; }
    if (id == BTN_PLAN_TOGGLE_DONE) { user_.togglePlanDay(user_.plan_day); user_.save(hal_); return; }
    if (id >= BTN_PLAN_CH_BASE && id < BTN_PLAN_CH_BASE + 10) {
        auto plan = getPlanDay(plan_index_, user_.plan_day, bible_);
        PlanLayout L = planLayout(hal_.width(), hal_.height(), plan.chapters.size());
        int pages = std::max(1, ((int)plan.chapters.size() + L.per_page - 1) / L.per_page);
        int page = std::max(0, std::min(plan_page_, pages - 1));
        size_t ci = (size_t)page * (size_t)L.per_page + (size_t)(id - BTN_PLAN_CH_BASE);
        if ((id - BTN_PLAN_CH_BASE) < L.per_page && ci < plan.chapters.size()) jumpTo(plan.chapters[ci], false, true);
        return;
    }

    // Settings
    if (id == BTN_SET_THEME)  { setTheme((ThemeId)(((int)user_.settings.theme + 1) % 3)); return; }
    if (id == BTN_SET_FONT)   { setFontSize((user_.settings.font_size + 1) % 4); return; }
    if (id == BTN_SET_RED)    { setRedLetter(!user_.settings.red_letter); return; }
    if (id == BTN_SET_ORIENT) { setLandscape(!user_.settings.landscape); return; }
    if (id == BTN_SET_AUTODIM){
        const uint8_t opts[] = {0, 30, 45, 60};
        int cur = 0;
        for (int i = 0; i < 4; ++i) if (opts[i] == user_.settings.auto_dim_sec) cur = i;
        user_.settings.auto_dim_sec = opts[(cur + 1) % 4];
        user_.save(hal_);
        return;
    }
    if (id == BTN_SET_SLEEP) {
        const uint16_t opts[] = {60, 180, 300, 0};
        int cur = 0;
        for (int i = 0; i < 4; ++i) if (opts[i] == user_.settings.sleep_sec) cur = i;
        user_.settings.sleep_sec = opts[(cur + 1) % 4];
        user_.save(hal_);
        return;
    }
    if (id == BTN_SET_PAGE)      { settings_page_ = (settings_page_ + 1) % 2; return; }
    if (id == BTN_SET_POWER_OFF) { openPowerOffConfirm(Screen::Settings); return; }
    if (id == BTN_POWER_CANCEL)  { openScreen(power_off_return_screen_); return; }
    if (id == BTN_POWER_CONFIRM) { beginPowerOff(); return; }

    // On-screen keyboard
    if (id == BTN_KBD_BKSP)  { if (!input_buf_.empty()) input_buf_.pop_back(); return; }
    if (id == BTN_KBD_SPACE) { if (input_buf_.size() < 48) input_buf_.push_back(' '); return; }
    if (id == BTN_KBD_MODE)  { kbd_digits_ = !kbd_digits_; return; }
    if (id == BTN_KBD_CLEAR) { input_buf_.clear(); return; }
    if (id == BTN_KBD_QUOTE) { if (input_buf_.size() < 48) input_buf_.push_back('"'); return; }
    if (id >= BTN_KBD_CHAR_BASE && id < BTN_KBD_CHAR_BASE + 128) {
        if (input_buf_.size() < 48) input_buf_.push_back((char)(id - BTN_KBD_CHAR_BASE));
        return;
    }
    if (id == BTN_KBD_GO) {
        if (screen_ == Screen::TypeRef) {
            auto pr = parseReference(input_buf_, bible_);
            if (pr.valid) jumpTo(pr.ref, true, true);
        } else if (screen_ == Screen::Search) {
            runSearchQuery(input_buf_, search_filter_);
        } else if (screen_ == Screen::NoteEditor) {
            user_.setNote(note_ref_, input_buf_);
            user_.save(hal_);
            openScreen(Screen::Reading);
        }
        return;
    }
}

void BibleApp::render() {
    dirty_ = false;
    if (!hal_.framebuffer()) return;
    if (!logged_screen_valid_ || logged_screen_ != screen_) {
#ifdef ARDUINO
        Serial.printf("[KJV] screen -> %s (t=%lu ms)\n", screenName(screen_), (unsigned long)hal_.millis());
#else
        std::printf("[KJV] screen -> %s (t=%lu ms)\n", screenName(screen_), (unsigned long)hal_.millis());
#endif
        logged_screen_ = screen_;
        logged_screen_valid_ = true;
    }
    hit_btns_.clear();
    Gfx g(hal_.framebuffer(), hal_.width(), hal_.height());
    ThemeColors t = getTheme(user_.settings.theme);

    switch (screen_) {
        case Screen::Splash:      renderSplash(g, t); break;
        case Screen::MissingSD:   renderMissingSD(g, t); break;
        case Screen::Home:        renderHome(g, t); break;
        case Screen::BookGrid:    renderBookGrid(g, t); break;
        case Screen::ChapterGrid: renderChapterGrid(g, t); break;
        case Screen::VerseGrid:   renderVerseGrid(g, t); break;
        case Screen::TypeRef:     renderTypeRef(g, t); break;
        case Screen::Reading:     renderReading(g, t); break;
        case Screen::Search:      renderSearch(g, t); break;
        case Screen::Bookmarks:   renderBookmarks(g, t); break;
        case Screen::ReadingPlan: renderReadingPlan(g, t); break;
        case Screen::Settings:    renderSettings(g, t); break;
        case Screen::NoteEditor:  renderNoteEditor(g, t); break;
        case Screen::About:           renderAbout(g, t); break;
        case Screen::PowerOffConfirm: renderPowerOffConfirm(g, t); break;
        case Screen::PowerOffMessage: renderPowerOffMessage(g, t); break;
    }
    hal_.flush();
}

void BibleApp::renderTopBar(Gfx& g, const ThemeColors& t, const char* title, bool show_back, bool show_home) {
    int W = g.width();
    g.fillRect(0, 0, W, 54, t.surface);
    g.drawHLine(0, 53, W, t.border);

    if (show_back) {
        Rect r{4, 3, 52, 48};
        bool pr = (pressed_btn_id_ == BTN_BACK);
        g.fillRoundRect(r.x, r.y, r.w, r.h, 8, pr ? t.surface_press : t.surface_alt);
        g.drawRoundRect(r.x, r.y, r.w, r.h, 8, t.border);
        g.drawIcon(IconId::Back, r.x + r.w / 2, r.y + r.h / 2, 18, t.text);
        addHit(BTN_BACK, r);
    }
    if (show_home) {
        Rect r{W - 56, 3, 52, 48};
        bool pr = (pressed_btn_id_ == BTN_HOME);
        g.fillRoundRect(r.x, r.y, r.w, r.h, 8, pr ? t.surface_press : t.surface_alt);
        g.drawRoundRect(r.x, r.y, r.w, r.h, 8, t.border);
        g.drawIcon(IconId::Home, r.x + r.w / 2, r.y + r.h / 2, 18, t.accent);
        addHit(BTN_HOME, r);
    }

    Rect titleBox{60, 4, W - 120, 46};
    g.drawTextCentered(font_ui_lg, titleBox, title, t.text);
}

void BibleApp::renderSplash(Gfx& g, const ThemeColors& t) {
    int W = g.width(), H = g.height();
    g.clear(t.bg);
    // Subtle reverent frame
    g.drawRoundRect(16, 16, W - 32, H - 32, 14, t.border);
    g.drawRoundRect(20, 20, W - 40, H - 40, 11, t.border);

    int cy = H / 2 - 48;
    const char* reset_note = hal_.lastResetText();
    if (W > H && reset_note && reset_note[0]) cy -= 24;
    // Golden medallion with cross & open Bible
    g.drawCircle(W / 2, cy - 20, 46, t.accent);
    g.drawCircle(W / 2, cy - 20, 44, t.accent);
    g.drawIcon(IconId::Cross, W / 2, cy - 30, 38, t.accent);
    g.drawIcon(IconId::OpenBible, W / 2, cy + 10, 42, t.text_muted);

    g.drawTextCentered(font_title, {24, cy + 46, W - 48, 38}, APP_BRAND_NAME, t.text);
    g.drawTextCentered(font_ui_sm, {24, cy + 88, W - 48, 26}, APP_SUBTITLE, t.text_muted);
    g.drawHLine(W / 2 - 48, cy + 124, 96, t.accent);
    g.drawTextCentered(font_read_sm_it, {24, cy + 136, W - 48, 28}, "\"Thy word is a lamp unto my feet\"", t.text_muted);
    const char* rr = hal_.lastResetText();
    const bool show_rr = rr && rr[0];
    g.drawTextCentered(font_ui_sm, {24, H - (show_rr ? 70 : 54), W - 48, 22}, "Free & Open Source  |  Silent Mode", t.text_muted);
    // Small note of why the device last started, so it can be reported without a serial cable.
    if (show_rr) {
        const AAFont& f = g.textWidth(font_ui_sm, rr) > W - 48 ? font_sup_sm : font_ui_sm;
        g.drawTextCentered(f, {24, H - 46, W - 48, 20}, rr, t.text_muted);
    }
}

void BibleApp::renderMissingSD(Gfx& g, const ThemeColors& t) {
    if (g.width() > g.height()) {
        int W = g.width();
        g.clear(t.bg);
        const char* title = "Insert microSD card";
        const char* l1 = "Insert microSD card (kjv folder)";
        const char* l2 = "Use FAT32. exFAT is not supported.";
        if (std::strcmp(sd_problem_, "nofiles") == 0) {
            title = "Bible files not found"; l1 = "The microSD card is mounted, but kjv.bin is missing."; l2 = "Copy the kjv folder onto a FAT32 card.";
        } else if (std::strcmp(sd_problem_, "invalid") == 0) {
            title = "Bible files invalid"; l1 = "kjv.bin could not be read as KJV data."; l2 = "Recopy /kjv/kjv.bin and kjv.idx.";
        } else if (std::strcmp(sd_problem_, "exfat") == 0 || std::strcmp(sd_problem_, "ntfs") == 0) {
            title = std::strcmp(sd_problem_, "exfat") == 0 ? "Card is exFAT" : "Card is NTFS";
            l1 = "Format as FAT32"; l2 = "Formatting erases the card. Back up your files first.";
        } else if (std::strcmp(sd_problem_, "cardfail") == 0) {
            title = "Cannot read microSD card"; l1 = "A card was detected, but its files could not be opened."; l2 = "Reinsert the card. Use FAT32.";
        }
        g.drawTextCentered(font_title, {8, 45, W - 16, 40}, title, t.text);
        g.drawTextCentered(font_ui_sm, {12, 105, W - 24, 28}, l1, t.text);
        g.drawTextCentered(font_ui_sm, {12, 140, W - 24, 28}, l2, t.text_muted);
        Rect retry{W / 2 - 110, 220, 220, 62};
        g.drawButton(retry, "Check SD Card", font_ui_lg, t.accent, t.accent, t.accent_text, pressed_btn_id_ == BTN_RETRY_SD, t.surface_press, 12);
        addHit(BTN_RETRY_SD, retry);
        return;
    }
    int W = g.width(), H = g.height();
    g.clear(t.bg);
    g.drawIcon(IconId::OpenBible, W / 2, 90, 52, t.accent);
    if (std::strcmp(sd_problem_, "nofiles") == 0) {
        g.drawTextCentered(font_title, {16, 136, W - 32, 36}, "Bible files not found", t.text);
        g.drawTextCentered(font_ui_md, {12, 186, W - 24, 26}, "The microSD card is mounted,", t.text);
        g.drawTextCentered(font_ui_md, {12, 214, W - 24, 26}, "but kjv.bin is missing.", t.text);
        g.drawTextCentered(font_ui_sm, {12, 254, W - 24, 24}, "Copy the kjv folder onto a FAT32 card.", t.text_muted);
    } else if (std::strcmp(sd_problem_, "invalid") == 0) {
        g.drawTextCentered(font_title, {16, 136, W - 32, 36}, "Bible files invalid", t.text);
        g.drawTextCentered(font_ui_md, {12, 186, W - 24, 26}, "kjv.bin was found but could", t.text);
        g.drawTextCentered(font_ui_md, {12, 214, W - 24, 26}, "not be read as KJV data.", t.text);
        g.drawTextCentered(font_ui_sm, {12, 254, W - 24, 24}, "Recopy /kjv/kjv.bin and kjv.idx.", t.text_muted);
    } else if (std::strcmp(sd_problem_, "exfat") == 0 || std::strcmp(sd_problem_, "ntfs") == 0) {
        g.drawTextCentered(font_title, {8, 136, W - 16, 36},
            std::strcmp(sd_problem_, "exfat") == 0 ? "Card is exFAT" : "Card is NTFS", t.text);
        g.drawTextCentered(font_ui_lg, {12, 186, W - 24, 28}, "Format as FAT32", t.text);
        g.drawTextCentered(font_ui_sm, {12, 218, W - 24, 24}, "Formatting erases the card.", t.text_muted);
        g.drawTextCentered(font_ui_sm, {12, 244, W - 24, 24}, "Back up files, then recopy the kjv folder.", t.text_muted);
    } else if (std::strcmp(sd_problem_, "cardfail") == 0) {
        g.drawTextCentered(font_title, {8, 136, W - 16, 36}, "Cannot read microSD card", t.text);
        g.drawTextCentered(font_ui_md, {12, 186, W - 24, 26}, "A card was detected, but", t.text);
        g.drawTextCentered(font_ui_md, {12, 214, W - 24, 26}, "its files could not be opened.", t.text);
        g.drawTextCentered(font_ui_sm, {12, 254, W - 24, 24}, "Reinsert the card. Use FAT32.", t.text_muted);
    } else {
        g.drawTextCentered(font_title, {8, 136, W - 16, 36}, "Insert microSD card", t.text);
        g.drawTextCentered(font_ui_md, {12, 186, W - 24, 26}, "Insert microSD card (kjv folder)", t.text);
        g.drawTextCentered(font_ui_md, {12, 214, W - 24, 26}, "Use FAT32. exFAT is not supported.", t.text);
        g.drawTextCentered(font_ui_sm, {12, 254, W - 24, 24}, "Required: /kjv/kjv.bin & kjv.idx", t.text_muted);
    }

    Rect retry{W / 2 - 110, H - 120, 220, 62};
    g.drawButton(retry, "Check SD Card", font_ui_lg, t.accent, t.accent, t.accent_text, pressed_btn_id_ == BTN_RETRY_SD, t.surface_press, 12);
    addHit(BTN_RETRY_SD, retry);
}

void BibleApp::renderHome(Gfx& g, const ThemeColors& t) {
    int W = g.width();
    g.clear(t.bg);

    // Header
    g.fillRect(0, 0, W, 52, t.surface);
    g.drawHLine(0, 51, W, t.border);
    g.drawIcon(IconId::Cross, 22, 26, 20, t.accent);
    int bat = hal_.batteryPercent();
    Rect rPwr{W - 72, 4, 66, 44};
    bool prPwr = (pressed_btn_id_ == BTN_HOME_POWER_OFF);
    g.fillRoundRect(rPwr.x, rPwr.y, rPwr.w, rPwr.h, 8, prPwr ? t.surface_press : t.surface_alt);
    g.drawRoundRect(rPwr.x, rPwr.y, rPwr.w, rPwr.h, 8, t.border);
    g.drawIcon(IconId::Power, rPwr.x + 17, rPwr.y + rPwr.h / 2, 16, t.accent);
    g.drawText(font_ui_sm, rPwr.x + 31, rPwr.y + 13, "Off", t.text);
    addHit(BTN_HOME_POWER_OFF, rPwr);
    int title_right = rPwr.x - 8;
    if (bat >= 0) {
        char bbuf[16];
        std::snprintf(bbuf, sizeof(bbuf), "%d%%", bat);
        g.drawTextRight(font_ui_sm, rPwr.x - 8, 16, bbuf, t.text_muted);
        title_right = rPwr.x - 46;
    }
    const int title_w = std::max(80, title_right - 38);
    const bool use_lg = g.textWidth(font_ui_lg, APP_BRAND_NAME) <= title_w;
    g.drawText(use_lg ? font_ui_lg : font_ui_md, 38, use_lg ? 12 : 15, APP_BRAND_NAME, t.text, title_w);

    int pad = 12;
    if (!hal_.isLandscape()) {
        // Portrait 320x480: Big, effortless church-friendly layout (all buttons >= 56px!)
        int y = 62;

        // 1. Big "Go To Verse" primary CTA (Follow the Pastor!)
        Rect rGoto{pad, y, W - pad * 2, 60};
        g.drawButton(rGoto, "Go To Verse", font_ui_lg, t.accent, t.accent, t.accent_text,
                     pressed_btn_id_ == BTN_HOME_GOTO, t.surface_press, 12);
        addHit(BTN_HOME_GOTO, rGoto);
        y += 68;

        // 2. Continue Reading card (58px tall)
        Rect rCont{pad, y, W - pad * 2, 58};
        bool prC = (pressed_btn_id_ == BTN_HOME_CONTINUE);
        g.fillRoundRect(rCont.x, rCont.y, rCont.w, rCont.h, 12, prC ? t.surface_press : t.surface);
        g.drawRoundRect(rCont.x, rCont.y, rCont.w, rCont.h, 12, t.border);
        g.drawText(font_ui_sm, rCont.x + 14, rCont.y + 8, "CONTINUE READING", t.text_muted);
        std::string curRef = bible_.formatRef(user_.last_pos, true);
        g.drawText(font_ui_lg, rCont.x + 14, rCont.y + 27, curRef.c_str(), t.text, rCont.w - 48);
        g.drawIcon(IconId::Forward, rCont.x + rCont.w - 22, rCont.y + rCont.h / 2, 16, t.accent);
        addHit(BTN_HOME_CONTINUE, rCont);
        y += 66;

        // 3. Verse of the Day card (108px tall, tappable!)
        Rect rVotd{pad, y, W - pad * 2, 108};
        bool prV = (pressed_btn_id_ == BTN_HOME_VOTD);
        g.fillRoundRect(rVotd.x, rVotd.y, rVotd.w, rVotd.h, 12, prV ? t.surface_press : t.surface);
        g.drawRoundRect(rVotd.x, rVotd.y, rVotd.w, rVotd.h, 12, t.border);
        g.fillRect(rVotd.x + 12, rVotd.y + 12, 3, rVotd.h - 24, t.accent);
        BibleRef votdRef = getVerseOfTheDay(hal_.dayOfYear(), 0);
        std::string vtitle = "VERSE OF THE DAY  -  " + bible_.formatRef(votdRef, true);
        g.drawText(font_ui_sm, rVotd.x + 22, rVotd.y + 10, vtitle.c_str(), t.accent, rVotd.w - 32);
        Verse vv;
        if (!votd_cached_ || !(votd_ref_ == votdRef)) {
            votd_ref_ = votdRef;
            votd_plain_.clear();
            if (bible_.loadVerseById(hal_, bible_.refToVerseId(votdRef), vv)) {
                votd_plain_ = BibleData::stripMarkup(vv.text);
            }
            votd_cached_ = true;
        }
        if (!votd_plain_.empty()) {
            std::string plain = votd_plain_;
            // Render up to 2 crisp wrapped lines
            int max_w = rVotd.w - 32;
            std::string l1, l2;
            size_t pos = 0;
            while (pos < plain.size()) {
                size_t sp = plain.find(' ', pos);
                std::string w = (sp == std::string::npos) ? plain.substr(pos) : plain.substr(pos, sp - pos + 1);
                if (l2.empty() && g.textWidth(font_read_sm, (l1 + w).c_str()) <= max_w) l1 += w;
                else l2 += w;
                if (sp == std::string::npos) break;
                pos = sp + 1;
            }
            g.drawText(font_read_sm, rVotd.x + 22, rVotd.y + 34, l1.c_str(), t.text, max_w);
            if (!l2.empty()) g.drawText(font_read_sm, rVotd.x + 22, rVotd.y + 62, l2.c_str(), t.text, max_w);
        }
        addHit(BTN_HOME_VOTD, rVotd);
        y += 116;

        // 4. 2x2 Big Navigation Tiles (each 144x68!)
        int bw = (W - pad * 3) / 2;
        int bh = 68;
        struct Tile { int id; const char* lbl; IconId ic; };
        Tile tiles[4] = {
            {BTN_HOME_SEARCH,    "Search",    IconId::Search},
            {BTN_HOME_BOOKMARKS, "Bookmarks", IconId::Bookmark},
            {BTN_HOME_PLAN,      "1-Yr Plan", IconId::Plan},
            {BTN_HOME_SETTINGS,  "Settings",  IconId::Settings},
        };
        for (int i = 0; i < 4; ++i) {
            int col = i % 2, row = i / 2;
            Rect r{pad + col * (bw + pad), y + row * (bh + 10), bw, bh};
            bool pr = (pressed_btn_id_ == tiles[i].id);
            g.fillRoundRect(r.x, r.y, r.w, r.h, 12, pr ? t.surface_press : t.surface);
            g.drawRoundRect(r.x, r.y, r.w, r.h, 12, t.border);
            g.drawIcon(tiles[i].ic, r.x + 22, r.y + r.h / 2, 20, t.accent);
            g.drawText(font_ui_md, r.x + 40, r.y + (r.h - (font_ui_md.ascent + font_ui_md.descent)) / 2, tiles[i].lbl, t.text);
            addHit(tiles[i].id, r);
        }
    } else {
        // Landscape 480x320: Left column (Go To + Continue + VOTD), Right column (2x2 tiles)
        int left_w = 248;
        Rect rGoto{pad, 62, left_w, 58};
        g.drawButton(rGoto, "Go To Verse", font_ui_lg, t.accent, t.accent, t.accent_text, pressed_btn_id_ == BTN_HOME_GOTO, t.surface_press, 12);
        addHit(BTN_HOME_GOTO, rGoto);

        Rect rCont{pad, 128, left_w, 56};
        g.fillRoundRect(rCont.x, rCont.y, rCont.w, rCont.h, 12, t.surface);
        g.drawRoundRect(rCont.x, rCont.y, rCont.w, rCont.h, 12, t.border);
        g.drawText(font_ui_sm, rCont.x + 12, rCont.y + 7, "CONTINUE", t.text_muted);
        g.drawText(font_ui_md, rCont.x + 12, rCont.y + 27, bible_.formatRef(user_.last_pos, true).c_str(), t.text, left_w - 24);
        addHit(BTN_HOME_CONTINUE, rCont);

        Rect rVotd{pad, 192, left_w, 114};
        g.fillRoundRect(rVotd.x, rVotd.y, rVotd.w, rVotd.h, 12, t.surface);
        g.drawRoundRect(rVotd.x, rVotd.y, rVotd.w, rVotd.h, 12, t.border);
        BibleRef votdRef = getVerseOfTheDay(hal_.dayOfYear(), 0);
        g.drawText(font_ui_sm, rVotd.x + 12, rVotd.y + 10, bible_.formatRef(votdRef, true).c_str(), t.accent);
        Verse vv;
        if (!votd_cached_ || !(votd_ref_ == votdRef)) {
            votd_ref_ = votdRef;
            votd_plain_.clear();
            if (bible_.loadVerseById(hal_, bible_.refToVerseId(votdRef), vv)) {
                votd_plain_ = BibleData::stripMarkup(vv.text);
            }
            votd_cached_ = true;
        }
        if (!votd_plain_.empty()) {
            std::string plain = votd_plain_;
            g.drawText(font_read_sm, rVotd.x + 12, rVotd.y + 36, plain.c_str(), t.text, left_w - 24);
        }
        addHit(BTN_HOME_VOTD, rVotd);

        int rx = pad + left_w + pad;
        int rw = (W - rx - pad * 2) / 2;
        int rh = 116;
        struct Tile { int id; const char* lbl; IconId ic; };
        Tile tiles[4] = {
            {BTN_HOME_SEARCH,    "Search",    IconId::Search},
            {BTN_HOME_BOOKMARKS, "Saved",     IconId::Bookmark},
            {BTN_HOME_PLAN,      "Plan",      IconId::Plan},
            {BTN_HOME_SETTINGS,  "Settings",  IconId::Settings},
        };
        for (int i = 0; i < 4; ++i) {
            int col = i % 2, row = i / 2;
            Rect r{rx + col * (rw + pad), 62 + row * (rh + 12), rw, rh};
            g.fillRoundRect(r.x, r.y, r.w, r.h, 12, pressed_btn_id_ == tiles[i].id ? t.surface_press : t.surface);
            g.drawRoundRect(r.x, r.y, r.w, r.h, 12, t.border);
            g.drawIcon(tiles[i].ic, r.x + r.w / 2, r.y + 38, 24, t.accent);
            g.drawTextCentered(font_ui_md, {r.x, r.y + 66, r.w, 32}, tiles[i].lbl, t.text);
            addHit(tiles[i].id, r);
        }
    }
}

void BibleApp::renderBookGrid(Gfx& g, const ThemeColors& t) {
    int W = g.width(), H = g.height();
    g.clear(t.bg);
    renderTopBar(g, t, "Select Book");

    // Top row: Big OT / NT tabs + Type Ref button (all 50px tall!)
    int y = 60;
    int pad = 8;
    int tab_w = (W - pad * 4) / 3;
    Rect rOT{pad, y, tab_w, 50};
    Rect rNT{pad * 2 + tab_w, y, tab_w, 50};
    Rect rType{pad * 3 + tab_w * 2, y, W - (pad * 4 + tab_w * 2), 50};

    g.drawButton(rOT, "Old Test.", font_ui_md, nav_testament_ == 0 ? t.accent : t.surface, t.border,
                 nav_testament_ == 0 ? t.accent_text : t.text, pressed_btn_id_ == BTN_TAB_OT, t.surface_press, 10);
    g.drawButton(rNT, "New Test.", font_ui_md, nav_testament_ == 1 ? t.accent : t.surface, t.border,
                 nav_testament_ == 1 ? t.accent_text : t.text, pressed_btn_id_ == BTN_TAB_NT, t.surface_press, 10);
    g.drawButton(rType, "Type Ref", font_ui_md, t.surface_alt, t.accent, t.accent,
                 pressed_btn_id_ == BTN_OPEN_TYPEREF, t.surface_press, 10);
    addHit(BTN_TAB_OT, rOT);
    addHit(BTN_TAB_NT, rNT);
    addHit(BTN_OPEN_TYPEREF, rType);

    // Collect books for selected testament
    std::vector<uint8_t> bidxs;
    for (uint8_t i = 0; i < bible_.bookCount(); ++i) {
        if (bible_.book(i).testament == nav_testament_) bidxs.push_back(i);
    }

    int cols = hal_.isLandscape() ? 5 : 3;
    int rows = hal_.isLandscape() ? 3 : 5;
    int per_page = cols * rows;
    int max_page = std::max(0, ((int)bidxs.size() - 1) / per_page);
    if (nav_book_page_ > max_page) nav_book_page_ = max_page;

    // Show section label for first book on this page
    int start = nav_book_page_ * per_page;
    if (start < (int)bidxs.size()) {
        std::string sec = BibleData::sectionName(bible_.book(bidxs[start]).section);
        char pbuf[64];
        std::snprintf(pbuf, sizeof(pbuf), "%s  (Page %d/%d)", sec.c_str(), nav_book_page_ + 1, max_page + 1);
        g.drawText(font_ui_sm, 12, 115, pbuf, t.text_muted);
    }

    int gy0 = 138;
    int footer_h = 56;
    int avail_h = H - gy0 - footer_h - 4;
    int cell_w = (W - pad * (cols + 1)) / cols;
    int cell_h = std::max(48, (avail_h - (rows - 1) * 6) / rows);

    for (int i = 0; i < per_page && start + i < (int)bidxs.size(); ++i) {
        uint8_t bi = bidxs[start + i];
        int c = i % cols, r = i / cols;
        Rect br{pad + c * (cell_w + pad), gy0 + r * (cell_h + 6), cell_w, cell_h};
        bool is_cur = (bi == user_.last_pos.book);
        g.drawButton(br, bible_.book(bi).short_name, font_ui_md,
                     is_cur ? t.surface_alt : t.surface,
                     is_cur ? t.accent : t.border,
                     is_cur ? t.accent : t.text,
                     pressed_btn_id_ == BTN_BOOK_BASE + bi, t.surface_press, 10);
        addHit(BTN_BOOK_BASE + bi, br);
    }

    // Bottom Prev / Next page buttons (50px tall)
    if (max_page > 0) {
        Rect rP{pad, H - 54, 120, 48};
        Rect rN{W - pad - 120, H - 54, 120, 48};
        if (nav_book_page_ > 0) {
            g.drawButton(rP, "< Prev", font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == BTN_GRID_PREV, t.surface_press, 10);
            addHit(BTN_GRID_PREV, rP);
        }
        if (nav_book_page_ < max_page) {
            g.drawButton(rN, "Next >", font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == BTN_GRID_NEXT, t.surface_press, 10);
            addHit(BTN_GRID_NEXT, rN);
        }
    }
}

void BibleApp::renderChapterGrid(Gfx& g, const ThemeColors& t) {
    int W = g.width(), H = g.height();
    g.clear(t.bg);
    const auto& bi = bible_.book(nav_book_);
    renderTopBar(g, t, bi.name);

    g.drawText(font_ui_sm, 14, 60, "Tap a Chapter:", t.text_muted);

    int cols = hal_.isLandscape() ? 7 : 5;
    int rows = hal_.isLandscape() ? 3 : 6;
    int per_page = cols * rows;
    int total = bi.chapter_count;
    int max_page = std::max(0, (total - 1) / per_page);
    if (nav_ch_page_ > max_page) nav_ch_page_ = max_page;

    int pad = 8;
    int gy0 = 86;
    int footer_h = (max_page > 0) ? 58 : 10;
    int avail_h = H - gy0 - footer_h;
    int cell_w = (W - pad * (cols + 1)) / cols;
    int cell_h = std::max(48, std::min(58, (avail_h - (rows - 1) * 6) / rows));

    int start = nav_ch_page_ * per_page + 1;
    for (int i = 0; i < per_page && start + i <= total; ++i) {
        int ch = start + i;
        int c = i % cols, r = i / cols;
        Rect br{pad + c * (cell_w + pad), gy0 + r * (cell_h + 6), cell_w, cell_h};
        char num[16];
        std::snprintf(num, sizeof(num), "%d", ch);
        bool is_cur = (nav_book_ == user_.last_pos.book && ch == user_.last_pos.chapter);
        g.drawButton(br, num, font_ui_lg,
                     is_cur ? t.accent : t.surface, is_cur ? t.accent : t.border,
                     is_cur ? t.accent_text : t.text,
                     pressed_btn_id_ == BTN_CH_BASE + ch, t.surface_press, 10);
        addHit(BTN_CH_BASE + ch, br);
    }

    if (max_page > 0) {
        Rect rP{pad, H - 54, 118, 48};
        Rect rN{W - pad - 118, H - 54, 118, 48};
        char pbuf[24];
        std::snprintf(pbuf, sizeof(pbuf), "%d / %d", nav_ch_page_ + 1, max_page + 1);
        g.drawTextCentered(font_ui_md, {126, H - 54, W - 252, 48}, pbuf, t.text_muted);
        if (nav_ch_page_ > 0) {
            g.drawButton(rP, "< Prev", font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == BTN_GRID_PREV, t.surface_press, 10);
            addHit(BTN_GRID_PREV, rP);
        }
        if (nav_ch_page_ < max_page) {
            g.drawButton(rN, "Next >", font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == BTN_GRID_NEXT, t.surface_press, 10);
            addHit(BTN_GRID_NEXT, rN);
        }
    }
}

void BibleApp::renderVerseGrid(Gfx& g, const ThemeColors& t) {
    int W = g.width(), H = g.height();
    g.clear(t.bg);
    std::string title = bible_.formatRef({nav_book_, nav_chapter_, 1}, false);
    renderTopBar(g, t, title.c_str());

    int pad = 8;
    // Quick "Read from Verse 1" button (50px tall)
    Rect rStart{pad, 60, W - pad * 2, 50};
    g.drawButton(rStart, "Read from Beginning of Chapter", font_ui_md, t.accent, t.accent, t.accent_text,
                 pressed_btn_id_ == BTN_CH_START, t.surface_press, 10);
    addHit(BTN_CH_START, rStart);

    if (nav_book_ >= bible_.bookCount()) nav_book_ = 0;
    const auto& ci = bible_.chapterInfo(nav_book_, nav_chapter_);
    int total = ci.verse_count;
    int cols = hal_.isLandscape() ? 7 : 5;
    int rows = hal_.isLandscape() ? 2 : 5;
    int per_page = cols * rows;
    int max_page = std::max(0, (total - 1) / per_page);
    if (nav_v_page_ > max_page) nav_v_page_ = max_page;

    int gy0 = 118;
    int footer_h = (max_page > 0) ? 58 : 10;
    int avail_h = H - gy0 - footer_h;
    int cell_w = (W - pad * (cols + 1)) / cols;
    int cell_h = std::max(48, std::min(56, (avail_h - (rows - 1) * 6) / rows));

    int start = nav_v_page_ * per_page + 1;
    for (int i = 0; i < per_page && start + i <= total; ++i) {
        int v = start + i;
        int c = i % cols, r = i / cols;
        Rect br{pad + c * (cell_w + pad), gy0 + r * (cell_h + 6), cell_w, cell_h};
        char num[16];
        std::snprintf(num, sizeof(num), "%d", v);
        g.drawButton(br, num, font_ui_lg, t.surface, t.border, t.text,
                     pressed_btn_id_ == BTN_VS_BASE + v, t.surface_press, 10);
        addHit(BTN_VS_BASE + v, br);
    }

    if (max_page > 0) {
        Rect rP{pad, H - 54, 118, 48};
        Rect rN{W - pad - 118, H - 54, 118, 48};
        if (nav_v_page_ > 0) {
            g.drawButton(rP, "< Prev", font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == BTN_GRID_PREV, t.surface_press, 10);
            addHit(BTN_GRID_PREV, rP);
        }
        if (nav_v_page_ < max_page) {
            g.drawButton(rN, "Next >", font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == BTN_GRID_NEXT, t.surface_press, 10);
            addHit(BTN_GRID_NEXT, rN);
        }
    }
}

void BibleApp::renderKeyboard(Gfx& g, const ThemeColors& t, int y0, bool allow_quotes, const char* go_label) {
    int W = g.width(), H = g.height();
    int pad = 4;
    int avail_h = H - y0 - 4;
    int rows = 5;
    int row_h = std::max(48, (avail_h - (rows - 1) * 4) / rows);
    if (y0 + rows * (row_h + 4) > H) {
        // Fit tightly while keeping >= 48px where possible
        row_h = (avail_h - (rows - 1) * 3) / rows;
    }

    static const char* ALPHA_ROWS[4] = {
        "ABCDEFG",
        "HIJKLMN",
        "OPQRSTU",
        "VWXYZ"
    };
    static const char* NUM_ROWS[4] = {
        "12345",
        "67890",
        ":.-'\"",
        "     "
    };

    for (int r = 0; r < 4; ++r) {
        const char* chars = kbd_digits_ ? NUM_ROWS[r] : ALPHA_ROWS[r];
        int len = (int)std::strlen(chars);
        if (kbd_digits_ && r == 3) continue;
        int kw = (W - pad * (len + 1)) / len;
        int ry = y0 + r * (row_h + 4);
        for (int c = 0; c < len; ++c) {
            char ch = chars[c];
            if (ch == ' ') continue;
            if (ch == '"' && !allow_quotes) continue;
            Rect kr{pad + c * (kw + pad), ry, kw, row_h};
            char lbl[2] = {ch, 0};
            int bid = BTN_KBD_CHAR_BASE + (int)std::tolower((unsigned char)ch);
            g.drawButton(kr, lbl, font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == bid, t.surface_press, 8);
            addHit(bid, kr);
        }
        // Add Backspace & Quote on row 3 of Alpha
        if (!kbd_digits_ && r == 3) {
            int bx = pad + len * (kw + pad);
            int bw = W - bx - pad;
            Rect rb{bx, ry, bw, row_h};
            g.drawButton(rb, "Del", font_ui_md, t.surface_alt, t.border, t.text, pressed_btn_id_ == BTN_KBD_BKSP, t.surface_press, 8);
            addHit(BTN_KBD_BKSP, rb);
        }
    }

    // Bottom action row: [123/ABC] [Space] [Del/Quote] [GO]
    int by = y0 + 4 * (row_h + 4);
    int w_mode = 68;
    int w_go = 84;
    int w_del = 58;
    int w_sp = W - pad * 5 - w_mode - w_go - w_del;
    Rect rMode{pad, by, w_mode, row_h};
    Rect rSp{rMode.x + rMode.w + pad, by, w_sp, row_h};
    Rect rDel{rSp.x + rSp.w + pad, by, w_del, row_h};
    Rect rGo{rDel.x + rDel.w + pad, by, w_go, row_h};

    g.drawButton(rMode, kbd_digits_ ? "ABC" : "123", font_ui_md, t.surface_alt, t.border, t.text, pressed_btn_id_ == BTN_KBD_MODE, t.surface_press, 8);
    g.drawButton(rSp, "Space", font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == BTN_KBD_SPACE, t.surface_press, 8);
    if (allow_quotes && !kbd_digits_) {
        g.drawButton(rDel, "\" \"", font_ui_md, t.surface_alt, t.border, t.text, pressed_btn_id_ == BTN_KBD_QUOTE, t.surface_press, 8);
        addHit(BTN_KBD_QUOTE, rDel);
    } else {
        g.drawButton(rDel, "Del", font_ui_md, t.surface_alt, t.border, t.text, pressed_btn_id_ == BTN_KBD_BKSP, t.surface_press, 8);
        addHit(BTN_KBD_BKSP, rDel);
    }
    g.drawButton(rGo, go_label, font_ui_md, t.accent, t.accent, t.accent_text, pressed_btn_id_ == BTN_KBD_GO, t.surface_press, 8);

    addHit(BTN_KBD_MODE, rMode);
    addHit(BTN_KBD_SPACE, rSp);
    addHit(BTN_KBD_GO, rGo);
}

void BibleApp::renderTypeRef(Gfx& g, const ThemeColors& t) {
    int W = g.width();
    g.clear(t.bg);
    renderTopBar(g, t, "Type Reference");

    // Input box
    Rect box{12, 62, W - 24, 48};
    g.fillRoundRect(box.x, box.y, box.w, box.h, 10, t.surface);
    g.drawRoundRect(box.x, box.y, box.w, box.h, 10, t.accent);
    std::string disp = input_buf_.empty() ? "e.g. jn 3 16  or  ps23" : (input_buf_ + "_");
    g.drawText(font_ui_lg, box.x + 12, box.y + 11, disp.c_str(),
               input_buf_.empty() ? t.text_muted : t.text, box.w - 24);

    // Live parsed preview pill
    auto pr = parseReference(input_buf_, bible_);
    Rect prev{12, 118, W - 24, 48};
    if (pr.valid) {
        std::string label = "Jump to: " + bible_.formatRef(pr.ref, true);
        g.drawButton(prev, label.c_str(), font_ui_md, t.accent, t.accent, t.accent_text, pressed_btn_id_ == BTN_KBD_GO, t.surface_press, 10);
        addHit(BTN_KBD_GO, prev);
    } else {
        g.fillRoundRect(prev.x, prev.y, prev.w, prev.h, 10, t.surface_alt);
        g.drawTextCentered(font_ui_sm, prev, "Type book + chapter + verse (tap 123 for numbers)", t.text_muted);
    }

    renderKeyboard(g, t, 174, false, "Go");
}

void BibleApp::renderReading(Gfx& g, const ThemeColors& t) {
    int W = g.width(), H = g.height();
    g.clear(t.bg);

    // Top bar (54px): [Home] [Back/History] [Book Chapter] [Sun Brightness]
    g.fillRect(0, 0, W, 54, t.surface);
    g.drawHLine(0, 53, W, t.border);

    Rect rHome{4, 3, 50, 48};
    g.fillRoundRect(rHome.x, rHome.y, rHome.w, rHome.h, 8, pressed_btn_id_ == BTN_HOME ? t.surface_press : t.surface_alt);
    g.drawIcon(IconId::Home, rHome.x + rHome.w / 2, rHome.y + rHome.h / 2, 18, t.accent);
    addHit(BTN_HOME, rHome);

    Rect rHist{58, 3, 50, 48};
    g.fillRoundRect(rHist.x, rHist.y, rHist.w, rHist.h, 8, pressed_btn_id_ == BTN_READ_HIST_BACK ? t.surface_press : t.surface_alt);
    g.drawIcon(IconId::Back, rHist.x + rHist.w / 2, rHist.y + rHist.h / 2, 18, user_.canGoBack() ? t.text : t.text_muted);
    addHit(BTN_READ_HIST_BACK, rHist);

    Rect rSun{W - 54, 3, 50, 48};
    g.fillRoundRect(rSun.x, rSun.y, rSun.w, rSun.h, 8, show_brightness_bar_ ? t.accent : (pressed_btn_id_ == BTN_BRIGHTNESS ? t.surface_press : t.surface_alt));
    g.drawIcon(IconId::Sun, rSun.x + rSun.w / 2, rSun.y + rSun.h / 2, 18, show_brightness_bar_ ? t.accent_text : t.accent);
    addHit(BTN_BRIGHTNESS, rSun);

    Rect rTitle{112, 3, W - 170, 48};
    uint8_t disp_v = (!pages_.empty() && page_idx_ < (int)pages_.size()) ? ((highlight_target_verse_ >= pages_[page_idx_].first_verse && highlight_target_verse_ <= pages_[page_idx_].last_verse) ? highlight_target_verse_ : pages_[page_idx_].first_verse) : user_.last_pos.verse;
    std::string refStr = bible_.formatRef({user_.last_pos.book, user_.last_pos.chapter, disp_v}, true);
    g.drawButton(rTitle, refStr.c_str(), font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == BTN_READ_TITLE, t.surface_press, 8);
    addHit(BTN_READ_TITLE, rTitle);

    // Scripture body
    if (page_idx_ < (int)pages_.size()) {
        const auto& pg = pages_[page_idx_];
        const AAFont& f_reg = readingFont(false);
        const AAFont& f_it  = readingFont(true);
        const AAFont& f_sup = supFont();

        for (const auto& ln : pg.lines) {
            if (ln.is_heading) {
                g.drawTextCentered(font_title, {12, ln.y, W - 24, ln.h - 6}, ln.spans[0].text.c_str(), t.accent);
                g.drawHLine(W / 2 - 36, ln.y + ln.h - 6, 72, t.border);
                continue;
            }

            // Highlight background (target jump verse OR user highlight OR selected verse)
            BibleRef vr{user_.last_pos.book, user_.last_pos.chapter, ln.verse_num};
            HighlightColor hc = user_.getHighlight(vr);
            if (ln.verse_num == selected_verse_) {
                g.fillRect(8, ln.y - 2, W - 16, ln.h + 1, t.surface_alt);
                g.fillRect(8, ln.y - 2, 3, ln.h + 1, t.accent);
            } else if (ln.verse_num == highlight_target_verse_) {
                g.fillRect(8, ln.y - 2, W - 16, ln.h + 1, t.jump_band);
                g.fillRect(8, ln.y - 2, 3, ln.h + 1, t.accent);
            } else if (hc != HighlightColor::None) {
                g.fillRect(8, ln.y - 2, W - 16, ln.h + 1, highlightBgColor(t, hc));
            }

            // Draw bookmark indicator on right margin if bookmarked
            if (ln.verse_num > 0 && !ln.spans.empty() && ln.spans[0].superscript && user_.isBookmarked(vr)) {
                g.drawIcon(IconId::BookmarkFilled, W - 9, ln.y + 8, 10, t.accent);
            }

            for (const auto& sp : ln.spans) {
                if (sp.superscript) {
                    g.drawText(f_sup, sp.x, ln.y + 1, sp.text.c_str(), t.verse_num);
                } else {
                    const AAFont& f = sp.italic ? f_it : f_reg;
                    uint16_t col = (sp.red && user_.settings.red_letter) ? t.red_letter : t.text;
                    g.drawText(f, sp.x, ln.y + 1, sp.text.c_str(), col);
                }
            }
        }
    }

    // Thin progress bar above bottom toolbar
    uint16_t gi = bible_.globalChapterIdx(user_.last_pos.book, user_.last_pos.chapter);
    int prog_w = (bible_.chapterCount() > 0) ? ((gi + 1) * W) / bible_.chapterCount() : 0;
    g.fillRect(0, H - 56, W, 2, t.border);
    g.fillRect(0, H - 56, prog_w, 2, t.accent);

    // Bottom bar (54px): [Prev 56px] [A- 48px] [Page X/Y] [A+ 48px] [Next 56px]
    g.fillRect(0, H - 54, W, 54, t.surface);
    Rect rPrev{4, H - 51, 56, 48};
    Rect rDec{64, H - 51, 48, 48};
    Rect rNext{W - 60, H - 51, 56, 48};
    Rect rInc{W - 112, H - 51, 48, 48};

    g.drawButton(rPrev, "<", font_ui_lg, t.surface_alt, t.border, t.text, pressed_btn_id_ == BTN_READ_PREV, t.surface_press, 8);
    g.drawButton(rDec, "A-", font_ui_md, t.surface_alt, t.border, user_.settings.font_size > 0 ? t.text : t.text_muted, pressed_btn_id_ == BTN_READ_FONT_DEC, t.surface_press, 8);
    g.drawButton(rInc, "A+", font_ui_md, t.surface_alt, t.border, user_.settings.font_size < 3 ? t.text : t.text_muted, pressed_btn_id_ == BTN_READ_FONT_INC, t.surface_press, 8);
    g.drawButton(rNext, ">", font_ui_lg, t.surface_alt, t.border, t.text, pressed_btn_id_ == BTN_READ_NEXT, t.surface_press, 8);

    addHit(BTN_READ_PREV, rPrev);
    addHit(BTN_READ_FONT_DEC, rDec);
    addHit(BTN_READ_FONT_INC, rInc);
    addHit(BTN_READ_NEXT, rNext);

    char pbuf[24];
    std::snprintf(pbuf, sizeof(pbuf), "%d/%d", page_idx_ + 1, std::max(1, (int)pages_.size()));
    g.drawTextCentered(font_ui_sm, {114, H - 51, W - 228, 48}, pbuf, t.text_muted);

    // Quick Sanctuary Brightness & Theme Overlay
    if (show_brightness_bar_) {
        Rect ov{10, 58, W - 20, 146};
        g.fillRoundRect(ov.x, ov.y, ov.w, ov.h, 12, t.surface);
        g.drawRoundRect(ov.x, ov.y, ov.w, ov.h, 12, t.accent);

        char bbuf[32];
        std::snprintf(bbuf, sizeof(bbuf), "Brightness: %u%%", (unsigned)user_.settings.brightness);
        g.drawText(font_ui_md, ov.x + 14, ov.y + 10, bbuf, t.text);

        Rect rSlider{24, ov.y + 38, W - 48, 36};
        g.fillRoundRect(rSlider.x, rSlider.y + 12, rSlider.w, 12, 6, t.surface_alt);
        int fill_w = ((user_.settings.brightness - 10) * rSlider.w) / 90;
        g.fillRoundRect(rSlider.x, rSlider.y + 12, std::max(12, fill_w), 12, 6, t.accent);
        g.fillCircle(rSlider.x + std::max(10, std::min(rSlider.w - 10, fill_w)), rSlider.y + 18, 12, t.accent);
        addHit(BTN_READ_BR_SLIDER, rSlider);

        int tw = (ov.w - 32) / 3;
        Rect rD{ov.x + 10, ov.y + 86, tw, 48};
        Rect rS{ov.x + 16 + tw, ov.y + 86, tw, 48};
        Rect rN{ov.x + 22 + tw * 2, ov.y + 86, tw, 48};
        g.drawButton(rD, "Day",   font_ui_md, user_.settings.theme == ThemeId::Day   ? t.accent : t.surface_alt, t.border, user_.settings.theme == ThemeId::Day   ? t.accent_text : t.text, false, 0, 8);
        g.drawButton(rS, "Sepia", font_ui_md, user_.settings.theme == ThemeId::Sepia ? t.accent : t.surface_alt, t.border, user_.settings.theme == ThemeId::Sepia ? t.accent_text : t.text, false, 0, 8);
        g.drawButton(rN, "Night", font_ui_md, user_.settings.theme == ThemeId::Night ? t.accent : t.surface_alt, t.border, user_.settings.theme == ThemeId::Night ? t.accent_text : t.text, false, 0, 8);
        addHit(BTN_READ_TH_DAY, rD);
        addHit(BTN_READ_TH_SEP, rS);
        addHit(BTN_READ_TH_NGT, rN);
    }

    // Verse Action Bar (when a verse is tapped)
    if (selected_verse_ > 0 && !show_brightness_bar_) {
        BibleRef vr{user_.last_pos.book, user_.last_pos.chapter, selected_verse_};
        Rect bar{8, H - 182, W - 16, 122};
        g.fillRoundRect(bar.x, bar.y, bar.w, bar.h, 12, t.surface);
        g.drawRoundRect(bar.x, bar.y, bar.w, bar.h, 12, t.accent);

        std::string vhdr = bible_.formatRef(vr, true);
        g.drawText(font_ui_md, bar.x + 12, bar.y + 8, vhdr.c_str(), t.accent);

        // Row 1: Bookmark, Note, Close
        int bw = (bar.w - 32) / 3;
        Rect rBm{bar.x + 8, bar.y + 34, bw, 42};
        Rect rNt{bar.x + 16 + bw, bar.y + 34, bw, 42};
        Rect rCl{bar.x + 24 + bw * 2, bar.y + 34, bw, 42};
        g.drawButton(rBm, user_.isBookmarked(vr) ? "Saved" : "Bookmark", font_ui_sm,
                     user_.isBookmarked(vr) ? t.accent : t.surface_alt, t.border,
                     user_.isBookmarked(vr) ? t.accent_text : t.text, false, 0, 8);
        g.drawButton(rNt, "Add Note", font_ui_sm, t.surface_alt, t.border, t.text, false, 0, 8);
        g.drawButton(rCl, "Done", font_ui_sm, t.surface_alt, t.border, t.text, false, 0, 8);
        addHit(BTN_VA_BOOKMARK, rBm);
        addHit(BTN_VA_NOTE, rNt);
        addHit(BTN_VA_CLOSE, rCl);

        // Row 2: Highlight swatches
        int sw = (bar.w - 36) / 5;
        Rect rG{bar.x + 8, bar.y + 82, sw, 32};
        Rect rS{bar.x + 12 + sw, bar.y + 82, sw, 32};
        Rect rK{bar.x + 16 + sw * 2, bar.y + 82, sw, 32};
        Rect rR{bar.x + 20 + sw * 3, bar.y + 82, sw, 32};
        Rect rX{bar.x + 24 + sw * 4, bar.y + 82, sw, 32};
        g.fillRoundRect(rG.x, rG.y, rG.w, rG.h, 6, t.hl_gold); g.drawRoundRect(rG.x, rG.y, rG.w, rG.h, 6, t.border);
        g.fillRoundRect(rS.x, rS.y, rS.w, rS.h, 6, t.hl_sage); g.drawRoundRect(rS.x, rS.y, rS.w, rS.h, 6, t.border);
        g.fillRoundRect(rK.x, rK.y, rK.w, rK.h, 6, t.hl_sky);  g.drawRoundRect(rK.x, rK.y, rK.w, rK.h, 6, t.border);
        g.fillRoundRect(rR.x, rR.y, rR.w, rR.h, 6, t.hl_rose); g.drawRoundRect(rR.x, rR.y, rR.w, rR.h, 6, t.border);
        g.drawButton(rX, "Clr", font_ui_sm, t.surface_alt, t.border, t.text, false, 0, 6);
        addHit(BTN_VA_HL_GOLD, rG);
        addHit(BTN_VA_HL_SAGE, rS);
        addHit(BTN_VA_HL_SKY,  rK);
        addHit(BTN_VA_HL_ROSE, rR);
        addHit(BTN_VA_HL_NONE, rX);
    }
}

void BibleApp::renderSearch(Gfx& g, const ThemeColors& t) {
    int W = g.width(), H = g.height();
    g.clear(t.bg);
    renderTopBar(g, t, "Search KJV");

    // Query bar (tappable to edit)
    Rect qbox{10, 60, W - 20, 48};
    g.fillRoundRect(qbox.x, qbox.y, qbox.w, qbox.h, 10, t.surface);
    g.drawRoundRect(qbox.x, qbox.y, qbox.w, qbox.h, 10, t.accent);
    std::string disp = input_buf_.empty() ? "Type words or \"phrase\"..." : input_buf_;
    g.drawText(font_ui_md, qbox.x + 12, qbox.y + 13, disp.c_str(),
               input_buf_.empty() ? t.text_muted : t.text, qbox.w - 24);
    addHit(BTN_SRCH_EDIT, qbox);

    if (search_show_kbd_) {
        g.drawText(font_ui_sm, 12, 114, "Use quotes for exact phrases: \"for god so loved\"", t.text_muted);
        renderKeyboard(g, t, 140, true, "Find");
        return;
    }

    // Filter pills (48px tall)
    int pad = 6;
    int fw = (W - pad * 5) / 4;
    const char* flbls[4] = {"All", "OT", "NT", "Book"};
    int fids[4] = {BTN_SRCH_FILTER_ALL, BTN_SRCH_FILTER_OT, BTN_SRCH_FILTER_NT, BTN_SRCH_FILTER_BK};
    for (int i = 0; i < 4; ++i) {
        Rect fr{pad + i * (fw + pad), 114, fw, 48};
        bool act = ((int)search_filter_ == i);
        g.drawButton(fr, flbls[i], font_ui_md, act ? t.accent : t.surface, t.border,
                     act ? t.accent_text : t.text, pressed_btn_id_ == fids[i], t.surface_press, 8);
        addHit(fids[i], fr);
    }

    // Stats + Top book breakdown
    char sbuf[96];
    std::snprintf(sbuf, sizeof(sbuf), "%u match%s (%.1f ms)",
                  (unsigned)search_res_.total_matches,
                  search_res_.total_matches == 1 ? "" : "es",
                  search_res_.elapsed_us / 1000.0);
    g.drawText(font_ui_sm, 12, 168, sbuf, t.accent);

    // Build compact book count summary
    std::string bsum;
    for (int b = 0; b < 66 && bsum.size() < 42; ++b) {
        if (search_res_.book_counts[b] > 0) {
            if (!bsum.empty()) bsum += "  ";
            char tmp[24];
            std::snprintf(tmp, sizeof(tmp), "%s:%u", bible_.book((uint8_t)b).short_name, (unsigned)search_res_.book_counts[b]);
            bsum += tmp;
        }
    }
    if (!bsum.empty()) {
        g.drawText(font_ui_sm, 12, 188, bsum.c_str(), t.text_muted, W - 24);
    }

    // Extract lowercase query words for result highlighting
    std::vector<std::string> qwords;
    {
        std::string cur;
        for (char ch : input_buf_) {
            if (std::isalpha((unsigned char)ch)) cur.push_back((char)std::tolower((unsigned char)ch));
            else if (!cur.empty()) { qwords.push_back(cur); cur.clear(); }
        }
        if (!cur.empty()) qwords.push_back(cur);
    }

    // Result cards (each 68px tall!)
    int ly = 212;
    int card_h = 68;
    int per_page = std::max(1, (H - ly - 56) / (card_h + 6));
    int max_scroll = std::max(0, ((int)search_res_.hits.size() - 1) / per_page);
    if (search_scroll_ > max_scroll) search_scroll_ = max_scroll;
    int start = search_scroll_ * per_page;

    if (search_res_.hits.empty()) {
        g.drawTextCentered(font_ui_md, {16, 240, W - 32, 40}, "No matching verses found.", t.text_muted);
    } else {
        for (int i = 0; i < per_page && start + i < (int)search_res_.hits.size(); ++i) {
            const auto& h = search_res_.hits[start + i];
            Rect cr{10, ly + i * (card_h + 6), W - 20, card_h};
            bool pr = (pressed_btn_id_ == BTN_SRCH_HIT_BASE + start + i);
            g.fillRoundRect(cr.x, cr.y, cr.w, cr.h, 10, pr ? t.surface_press : t.surface);
            g.drawRoundRect(cr.x, cr.y, cr.w, cr.h, 10, t.border);

            std::string rstr = bible_.formatRef({h.book_idx, h.chapter, h.verse}, true);
            g.drawText(font_ui_md, cr.x + 12, cr.y + 6, rstr.c_str(), t.accent);

            // Render highlighted snippet (up to 2 lines)
            int sx = cr.x + 12, sy = cr.y + 30;
            int max_x = cr.x + cr.w - 12;
            int line = 0;
            size_t p = 0;
            while (p < h.snippet.size() && line < 2) {
                size_t sp = h.snippet.find(' ', p);
                std::string tok = (sp == std::string::npos) ? h.snippet.substr(p) : h.snippet.substr(p, sp - p + 1);
                std::string low;
                for (char c : tok) if (std::isalpha((unsigned char)c)) low.push_back((char)std::tolower((unsigned char)c));
                bool is_match = std::find(qwords.begin(), qwords.end(), low) != qwords.end();
                int tw = g.textWidth(font_ui_sm, tok.c_str());
                if (sx + tw > max_x) {
                    line++;
                    if (line >= 2) break;
                    sx = cr.x + 12;
                    sy += 18;
                }
                if (is_match) {
                    g.fillRoundRect(sx - 2, sy, tw + 2, 17, 3, t.search_match);
                }
                sx = g.drawText(font_ui_sm, sx, sy, tok.c_str(), t.text);
                if (sp == std::string::npos) break;
                p = sp + 1;
            }
            addHit(BTN_SRCH_HIT_BASE + start + i, cr);
        }
    }

    // Footer Prev/Next
    if (max_scroll > 0) {
        Rect rP{10, H - 52, 110, 48};
        Rect rN{W - 120, H - 52, 110, 48};
        if (search_scroll_ > 0) {
            g.drawButton(rP, "< Prev", font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == BTN_SRCH_PREV, t.surface_press, 8);
            addHit(BTN_SRCH_PREV, rP);
        }
        if (search_scroll_ < max_scroll) {
            g.drawButton(rN, "Next >", font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == BTN_SRCH_NEXT, t.surface_press, 8);
            addHit(BTN_SRCH_NEXT, rN);
        }
    }
}

void BibleApp::renderBookmarks(Gfx& g, const ThemeColors& t) {
    int W = g.width(), H = g.height();
    g.clear(t.bg);
    renderTopBar(g, t, "Saved Verses");

    int pad = 8;
    int tw = (W - pad * 4) / 3;
    const char* tlbls[3] = {"Bookmarks", "Highlights", "Notes"};
    int tids[3] = {BTN_BM_TAB_0, BTN_BM_TAB_1, BTN_BM_TAB_2};
    for (int i = 0; i < 3; ++i) {
        Rect tr{pad + i * (tw + pad), 60, tw, 48};
        bool act = (bm_tab_ == i);
        g.drawButton(tr, tlbls[i], font_ui_sm, act ? t.accent : t.surface, t.border,
                     act ? t.accent_text : t.text, pressed_btn_id_ == tids[i], t.surface_press, 8);
        addHit(tids[i], tr);
    }

    int count = (bm_tab_ == 0) ? (int)user_.bookmarks.size()
              : (bm_tab_ == 1) ? (int)user_.highlights.size()
                               : (int)user_.notes.size();
    int ly = 118;
    int card_h = 68;
    int per_page = std::max(1, (H - ly - 56) / (card_h + 6));
    int max_scroll = std::max(0, (count - 1) / per_page);
    if (bm_scroll_ > max_scroll) bm_scroll_ = max_scroll;
    int start = bm_scroll_ * per_page;

    if (count == 0) {
        g.drawTextCentered(font_ui_md, {16, 180, W - 32, 32}, "Nothing saved yet.", t.text_muted);
        g.drawTextCentered(font_ui_sm, {16, 214, W - 32, 24}, "Tap any verse while reading to save it.", t.text_muted);
        return;
    }

    for (int i = 0; i < per_page && start + i < count; ++i) {
        int idx = start + i;
        Rect cr{10, ly + i * (card_h + 6), W - 20, card_h};
        g.fillRoundRect(cr.x, cr.y, cr.w, cr.h, 10, pressed_btn_id_ == BTN_BM_ITEM_BASE + idx ? t.surface_press : t.surface);
        g.drawRoundRect(cr.x, cr.y, cr.w, cr.h, 10, t.border);

        BibleRef ref = (bm_tab_ == 0) ? user_.bookmarks[idx]
                     : (bm_tab_ == 1) ? user_.highlights[idx].ref
                                      : user_.notes[idx].ref;
        if (bm_tab_ == 1) {
            g.fillRoundRect(cr.x + 6, cr.y + 8, 6, cr.h - 16, 3, highlightBgColor(t, user_.highlights[idx].color));
        }
        g.drawText(font_ui_md, cr.x + 18, cr.y + 8, bible_.formatRef(ref, true).c_str(), t.accent);
        if (bm_tab_ == 2) {
            g.drawText(font_ui_sm, cr.x + 18, cr.y + 34, user_.notes[idx].text.c_str(), t.text, cr.w - 30);
        } else {
            Verse v;
            if (bible_.loadVerseById(hal_, bible_.refToVerseId(ref), v)) {
                g.drawText(font_ui_sm, cr.x + 18, cr.y + 34, BibleData::stripMarkup(v.text).c_str(), t.text, cr.w - 30);
            }
        }
        addHit(BTN_BM_ITEM_BASE + idx, cr);
    }

    if (max_scroll > 0) {
        Rect rP{10, H - 52, 110, 48};
        Rect rN{W - 120, H - 52, 110, 48};
        if (bm_scroll_ > 0) { g.drawButton(rP, "< Prev", font_ui_md, t.surface, t.border, t.text, false, 0, 8); addHit(BTN_BM_PREV, rP); }
        if (bm_scroll_ < max_scroll) { g.drawButton(rN, "Next >", font_ui_md, t.surface, t.border, t.text, false, 0, 8); addHit(BTN_BM_NEXT, rN); }
    }
}

void BibleApp::renderReadingPlan(Gfx& g, const ThemeColors& t) {
    int W = g.width(), H = g.height();
    g.clear(t.bg);
    const PlanDef& def = planDef(plan_index_);
    renderTopBar(g, t, def.name);

    // Defensive: a saved day outside the plan can never reach the arithmetic.
    if (user_.plan_day < 1) user_.plan_day = 1;
    if (user_.plan_day > def.days) user_.plan_day = def.days;

    int pad = 12;
    auto plan = getPlanDay(plan_index_, user_.plan_day, bible_);
    PlanLayout L = planLayout(W, H, plan.chapters.size());
    // Day selector row
    Rect rPrev{L.prev_day.x, L.prev_day.y, L.prev_day.w, L.prev_day.h};
    Rect rNext{L.next_day.x, L.next_day.y, L.next_day.w, L.next_day.h};
    g.drawButton(rPrev, "<", font_ui_lg, t.surface, t.border, t.text, pressed_btn_id_ == BTN_PLAN_PREV_DAY, t.surface_press, 10);
    g.drawButton(rNext, ">", font_ui_lg, t.surface, t.border, t.text, pressed_btn_id_ == BTN_PLAN_NEXT_DAY, t.surface_press, 10);
    addHit(BTN_PLAN_PREV_DAY, rPrev);
    addHit(BTN_PLAN_NEXT_DAY, rNext);

    char dbuf[32];
    std::snprintf(dbuf, sizeof(dbuf), "Day %u of %u", (unsigned)user_.plan_day, (unsigned)def.days);
    g.drawTextCentered(font_ui_lg, {pad + 66, rPrev.y, W - (pad + 66) * 2, rPrev.h}, dbuf, t.text);

    // Progress bar
    uint16_t done_cnt = user_.planCompletedCount();
    if (done_cnt > def.days) done_cnt = def.days;
    char pbuf[48];
    std::snprintf(pbuf, sizeof(pbuf), "Canonical Plan: %u / %u days done", (unsigned)done_cnt, (unsigned)def.days);
    g.drawText(font_ui_sm, pad, L.progress_text.y, pbuf, t.text_muted);
    g.fillRoundRect(L.progress_bar.x, L.progress_bar.y, L.progress_bar.w, L.progress_bar.h, L.progress_bar.h / 2, t.surface_alt);
    int fw = def.days ? (done_cnt * (W - pad * 2)) / def.days : 0;
    if (fw > 0) g.fillRoundRect(pad, L.progress_bar.y, std::max(8, fw), L.progress_bar.h, L.progress_bar.h / 2, t.accent);

    // Chapters for today (only the ones that fit on this page are built)
    int pages = std::max(1, ((int)plan.chapters.size() + L.per_page - 1) / L.per_page);
    if (plan_page_ >= pages) plan_page_ = pages - 1;
    if (plan_page_ < 0) plan_page_ = 0;
    size_t first = (size_t)plan_page_ * (size_t)L.per_page;
    for (int i = 0; i < L.per_page && first + (size_t)i < plan.chapters.size(); ++i) {
        size_t ci = first + (size_t)i;
        const PlanBox& cb = L.chapter[i];
        Rect cr{cb.x, cb.y, cb.w, cb.h};
        std::string lbl = "Read " + bible_.formatRef(plan.chapters[ci], false);
        g.drawButton(cr, lbl.c_str(), font_ui_md, t.surface, t.border, t.text,
                     pressed_btn_id_ == BTN_PLAN_CH_BASE + i, t.surface_press, 10);
        addHit(BTN_PLAN_CH_BASE + i, cr);
        if ((i & 7) == 7) hal_.serviceWatchdog();
    }
    if (plan.chapters.empty()) {
        g.drawTextCentered(font_ui_md, {pad, L.top, W - pad * 2, 54}, "No reading listed for this day.", t.text_muted);
    }
    if (L.pager) {
        Rect pp{L.pager_prev.x, L.pager_prev.y, L.pager_prev.w, L.pager_prev.h};
        Rect pn{L.pager_next.x, L.pager_next.y, L.pager_next.w, L.pager_next.h};
        if (plan_page_ > 0) {
            g.drawButton(pp, "< Prev", font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == BTN_PLAN_PAGE_PREV, t.surface_press, 8);
            addHit(BTN_PLAN_PAGE_PREV, pp);
        }
        if (plan_page_ + 1 < pages) {
            g.drawButton(pn, "Next >", font_ui_md, t.surface, t.border, t.text, pressed_btn_id_ == BTN_PLAN_PAGE_NEXT, t.surface_press, 8);
            addHit(BTN_PLAN_PAGE_NEXT, pn);
        }
        char pg[24];
        std::snprintf(pg, sizeof(pg), "%d / %d", plan_page_ + 1, pages);
        g.drawTextCentered(font_ui_sm, {L.pager_label.x, L.pager_label.y, L.pager_label.w, L.pager_label.h}, pg, t.text_muted);
    }

    // Mark Complete button
    bool is_done = user_.isPlanDayDone(user_.plan_day);
    Rect rDone{L.done.x, L.done.y, L.done.w, L.done.h};
    const char* done_label = is_done ? "Completed (Tap to Undo)" : "Mark Day Complete";
    const AAFont& done_font = g.textWidth(font_ui_md, done_label) > rDone.w - 12 ? font_ui_sm : font_ui_md;
    g.drawButton(rDone, done_label, done_font,
                 is_done ? t.accent : t.surface_alt, t.accent,
                 is_done ? t.accent_text : t.accent,
                 pressed_btn_id_ == BTN_PLAN_TOGGLE_DONE, t.surface_press, 12);
    addHit(BTN_PLAN_TOGGLE_DONE, rDone);
}

void BibleApp::renderSettings(Gfx& g, const ThemeColors& t) {
    int W = g.width(), H = g.height();
    g.clear(t.bg);
    renderTopBar(g, t, "Settings");

    int pad = 12;
    int y = 62;
    int row_h = 56;

    auto drawRow = [&](int id, const char* label, const char* val) {
        Rect r{pad, y, W - pad * 2, row_h};
        g.fillRoundRect(r.x, r.y, r.w, r.h, 10, pressed_btn_id_ == id ? t.surface_press : t.surface);
        g.drawRoundRect(r.x, r.y, r.w, r.h, 10, t.border);
        g.drawText(font_ui_md, r.x + 14, r.y + 16, label, t.text);
        g.drawTextRight(font_ui_md, r.x + r.w - 14, r.y + 16, val, t.accent);
        if (id != BTN_NONE) addHit(id, r);
        y += row_h + 8;
    };

    const char* tNames[3] = {"Day", "Sepia", "Night"};
    const char* fNames[4] = {"Small", "Medium", "Large", "X-Large"};

    if (settings_page_ == 0) {
        drawRow(BTN_SET_THEME,  "Theme",       tNames[std::min<int>((int)user_.settings.theme, 2)]);
        drawRow(BTN_SET_FONT,   "Text Size",   fNames[std::min<int>(user_.settings.font_size, 3)]);
        drawRow(BTN_SET_RED,    "Red Letter",  user_.settings.red_letter ? "On" : "Off");
        drawRow(BTN_SET_ORIENT, "Orientation", user_.settings.landscape ? "Landscape" : "Portrait");

        // Interactive Brightness Slider row (68px tall)
        Rect br{pad, y, W - pad * 2, 68};
        g.fillRoundRect(br.x, br.y, br.w, br.h, 10, t.surface);
        g.drawRoundRect(br.x, br.y, br.w, br.h, 10, t.border);
        char bbuf[32];
        std::snprintf(bbuf, sizeof(bbuf), "Brightness: %u%%", (unsigned)user_.settings.brightness);
        g.drawText(font_ui_md, br.x + 14, br.y + 8, bbuf, t.text);
        int sx = 24, sw = W - 48;
        g.fillRoundRect(sx, br.y + 42, sw, 10, 5, t.surface_alt);
        int fw = ((user_.settings.brightness - 10) * sw) / 90;
        g.fillRoundRect(sx, br.y + 42, std::max(10, fw), 10, 5, t.accent);
        g.fillCircle(sx + std::max(10, std::min(sw - 10, fw)), br.y + 47, 11, t.accent);
        addHit(BTN_SET_BRIGHT, br);
        y += 76;
    } else {
        char dbuf[24], sbuf[24];
        if (user_.settings.auto_dim_sec == 0) std::strcpy(dbuf, "Off");
        else std::snprintf(dbuf, sizeof(dbuf), "%u sec", (unsigned)user_.settings.auto_dim_sec);
        if (user_.settings.sleep_sec == 0) std::strcpy(sbuf, "Never");
        else std::snprintf(sbuf, sizeof(sbuf), "%u min", (unsigned)(user_.settings.sleep_sec / 60));

        if (H < 360) {
            row_h = 46;
            auto drawCompactRow = [&](int id, const char* label, const char* val, bool accent_border) {
                Rect r{pad, y, W - pad * 2, row_h};
                g.fillRoundRect(r.x, r.y, r.w, r.h, 10, pressed_btn_id_ == id ? t.surface_press : t.surface);
                g.drawRoundRect(r.x, r.y, r.w, r.h, 10, accent_border ? t.accent : t.border);
                g.drawText(font_ui_md, r.x + 14, r.y + 11, label, t.text);
                g.drawTextRight(font_ui_md, r.x + r.w - 14, r.y + 11, val, t.accent);
                if (id != BTN_NONE) addHit(id, r);
                y += row_h + 6;
            };
            drawCompactRow(BTN_SET_AUTODIM,   "Auto-Dim", dbuf, false);
            drawCompactRow(BTN_SET_SLEEP,     "Screen Sleep", sbuf, false);
            drawCompactRow(BTN_SET_POWER_OFF, "Power Off", "Turn Off", true);
            Rect rInfo{pad, y, W - pad * 2, 34};
            g.fillRoundRect(rInfo.x, rInfo.y, rInfo.w, rInfo.h, 8, t.surface);
            g.drawRoundRect(rInfo.x, rInfo.y, rInfo.w, rInfo.h, 8, t.border);
            g.drawText(font_ui_sm, rInfo.x + 14, rInfo.y + 8, "Sound: Silent (Off)", t.text_muted);
            char vbuf[32];
            std::snprintf(vbuf, sizeof(vbuf), "v%s", APP_VERSION);
            g.drawTextRight(font_ui_sm, rInfo.x + rInfo.w - 14, rInfo.y + 8, vbuf, t.accent);
        } else {
            drawRow(BTN_SET_AUTODIM, "Auto-Dim", dbuf);
            drawRow(BTN_SET_SLEEP,   "Screen Sleep", sbuf);
            // Prominent Power Off row with accent border
            {
                Rect r{pad, y, W - pad * 2, row_h};
                g.fillRoundRect(r.x, r.y, r.w, r.h, 10, pressed_btn_id_ == BTN_SET_POWER_OFF ? t.surface_press : t.surface);
                g.drawRoundRect(r.x, r.y, r.w, r.h, 10, t.accent);
                g.drawIcon(IconId::Power, r.x + 24, r.y + r.h / 2, 18, t.accent);
                g.drawText(font_ui_md, r.x + 42, r.y + 16, "Power Off", t.text);
                g.drawTextRight(font_ui_md, r.x + r.w - 14, r.y + 16, "Turn Off", t.accent);
                addHit(BTN_SET_POWER_OFF, r);
                y += row_h + 8;
            }
            drawRow(BTN_NONE,        "Sound", "Silent (Off)");
            drawRow(BTN_NONE,        "Version", APP_VERSION);
        }
    }

    int half = (W - pad * 2 - 8) / 2;
    Rect rAbout{pad, H - 56, half, 48};
    g.drawButton(rAbout, "About & Licenses", font_ui_sm, t.surface_alt, t.border, t.text,
                 pressed_btn_id_ == BTN_SET_ABOUT, t.surface_press, 10);
    addHit(BTN_SET_ABOUT, rAbout);
    Rect rMore{pad + half + 8, H - 56, W - pad * 2 - 8 - half, 48};
    g.drawButton(rMore, settings_page_ == 0 ? "Power Options" : "Display Options",
                 font_ui_md, t.surface_alt, t.border, t.text, pressed_btn_id_ == BTN_SET_PAGE, t.surface_press, 10);
    addHit(BTN_SET_PAGE, rMore);
}

namespace {
struct AboutBlock { const char* text; bool heading; };
const AboutBlock kAbout[] = {
    {APP_BRAND_NAME "  v" APP_VERSION, true},
    {"Free and open source (MIT). Not for sale. Scripture is public domain.", false},
    {"Scripture", true},
    {"King James Version, 1769 Oxford standard text, from eBible.org (eng-kjv2006). Public domain in the United States. In the United Kingdom, the KJV is under perpetual Crown patent.", false},
    {"Components and licenses", true},
    {"KJV Pocket Bible software: MIT License.", false},
    {"Crimson Text font: SIL Open Font License 1.1. Copyright 2010 The Crimson Text Project Authors.", false},
    {"Inter font: SIL Open Font License 1.1. Copyright 2020 The Inter Project Authors.", false},
    {"ESP-IDF: Apache License 2.0.", false},
    {"Arduino-ESP32 core: GNU LGPL 2.1. The complete source and build files are provided, so you can relink or rebuild.", false},
    {"Freenove board definitions: display init values and pins follow the Freenove_ESP32_S3_Display examples (CC BY-NC-SA 3.0).", false},
    {"Source code", true},
    {"github.com/<to be published>", false},
    {"Full license texts are in the LICENSES folder of the source distribution.", false},
};

struct AboutLine {
    std::string text;
    bool heading = false;
    int h = 0;
};

struct OwnedAboutBlock { std::string text; bool heading; };
std::vector<AboutLine> aboutLines(const Gfx& g, const std::string& memory = "") {
    std::vector<AboutLine> out;
    int maxw = g.width() - 40;
    std::vector<OwnedAboutBlock> blocks;
    for (const auto& b : kAbout) blocks.push_back({b.text, b.heading});
    if (!memory.empty()) {
        blocks.push_back({"Memory and SD card", true});
        size_t start = 0;
        while (start <= memory.size()) {
            size_t end = memory.find('\n', start);
            if (end == std::string::npos) end = memory.size();
            blocks.push_back({memory.substr(start, end - start), false});
            start = end + 1;
        }
    }
    for (const auto& b : blocks) {
        const AAFont& f = b.heading ? font_ui_lg : font_ui_md;
        if (b.heading && !out.empty()) {
            AboutLine gap; gap.h = 12; out.push_back(gap);
        }
        std::string text = b.text, line;
        size_t pos = 0;
        auto push = [&]() {
            AboutLine l;
            l.text = line;
            l.heading = b.heading;
            l.h = b.heading ? 32 : 27;
            out.push_back(l);
            line.clear();
        };
        while (pos < text.size()) {
            size_t sp = text.find(' ', pos);
            std::string word = text.substr(pos, sp == std::string::npos ? std::string::npos : sp - pos);
            std::string next = line.empty() ? word : line + " " + word;
            if (!line.empty() && g.textWidth(f, next.c_str()) > maxw) {
                push();
                line = word;
            } else {
                line = next;
            }
            while (g.textWidth(f, line.c_str()) > maxw && line.size() > 1) {
                size_t n = line.size() - 1;
                while (n > 1 && g.textWidth(f, line.substr(0, n).c_str()) > maxw) --n;
                std::string rest = line.substr(n);
                line = line.substr(0, n);
                push();
                line = rest;
            }
            if (sp == std::string::npos) break;
            pos = sp + 1;
        }
        if (!line.empty()) push();
    }
    return out;
}

std::vector<size_t> aboutPages(const std::vector<AboutLine>& lines, int avail) {
    std::vector<size_t> starts{0};
    int used = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].text.empty() && starts.back() == i) continue;
        int need = lines[i].h;
        // Keep a heading with at least one following line.
        if (lines[i].heading && i + 1 < lines.size()) need += lines[i + 1].h;
        if (used + need > avail && i > starts.back()) {
            starts.push_back(i);
            used = 0;
        }
        used += lines[i].h;
    }
    return starts;
}
} // namespace

void BibleApp::scrollAbout(int direction) {
    Gfx g(hal_.framebuffer(), hal_.width(), hal_.height());
    auto lines = aboutLines(g, hal_.memoryReport());
    auto pages = aboutPages(lines, g.height() - 64 - 72);
    about_page_ = std::max(0, std::min((int)pages.size() - 1, about_page_ + direction));
    dirty_ = true;
}

void BibleApp::renderAbout(Gfx& g, const ThemeColors& t) {
    int W = g.width(), H = g.height();
    g.clear(t.bg);
    renderTopBar(g, t, "About & Licenses");
    auto lines = aboutLines(g, hal_.memoryReport());
    const int top = 64;
    const int bottom = H - 72;
    auto pages = aboutPages(lines, bottom - top);
    about_page_ = std::max(0, std::min((int)pages.size() - 1, about_page_));
    size_t start = pages[about_page_];
    size_t end = about_page_ + 1 < (int)pages.size() ? pages[about_page_ + 1] : lines.size();
    int y = top;
    for (size_t i = start; i < end; ++i) {
        if (!lines[i].text.empty() && y + lines[i].h <= bottom) {
            g.drawText(lines[i].heading ? font_ui_lg : font_ui_md, 20, y, lines[i].text.c_str(),
                       lines[i].heading ? t.accent : t.text);
        }
        y += lines[i].h;
    }

    Rect up{12, H - 64, 112, 56};
    Rect down{W - 124, H - 64, 112, 56};
    bool canUp = about_page_ > 0;
    bool canDown = about_page_ + 1 < (int)pages.size();
    g.drawButton(up, "Up", font_ui_lg, t.surface_alt, t.border, canUp ? t.text : t.text_muted,
                 pressed_btn_id_ == BTN_ABOUT_UP, t.surface_press, 10);
    g.drawButton(down, "Down", font_ui_lg, t.surface_alt, t.border, canDown ? t.text : t.text_muted,
                 pressed_btn_id_ == BTN_ABOUT_DOWN, t.surface_press, 10);
    if (canUp) addHit(BTN_ABOUT_UP, up);
    if (canDown) addHit(BTN_ABOUT_DOWN, down);
    char page[24];
    std::snprintf(page, sizeof(page), "%d / %d", about_page_ + 1, (int)pages.size());
    g.drawTextCentered(font_ui_md, {124, H - 64, W - 248, 56}, page, t.text_muted);
}

void BibleApp::renderNoteEditor(Gfx& g, const ThemeColors& t) {
    int W = g.width();
    g.clear(t.bg);
    std::string title = "Note: " + bible_.formatShortRef(note_ref_);
    renderTopBar(g, t, title.c_str());

    Rect box{12, 62, W - 24, 96};
    g.fillRoundRect(box.x, box.y, box.w, box.h, 10, t.surface);
    g.drawRoundRect(box.x, box.y, box.w, box.h, 10, t.accent);
    std::string disp = input_buf_.empty() ? "Type your verse note..." : (input_buf_ + "_");
    g.drawText(font_ui_md, box.x + 12, box.y + 12, disp.c_str(),
               input_buf_.empty() ? t.text_muted : t.text, box.w - 24);

    renderKeyboard(g, t, 170, false, "Save");
}


void BibleApp::openPowerOffConfirm(Screen return_screen) {
    power_off_return_screen_ = return_screen;
    openScreen(Screen::PowerOffConfirm);
}

void BibleApp::beginPowerOff() {
    if (bible_.isLoaded() && loaded_book_ != 255 && !pages_.empty() &&
        page_idx_ >= 0 && page_idx_ < (int)pages_.size()) {
        user_.last_pos.verse = pages_[page_idx_].first_verse;
    }
    user_.save(hal_);
    power_off_pending_ = true;
    power_off_shown_ms_ = hal_.millis();
    sleeping_ = false;
    dimmed_ = false;
    screen_ = Screen::PowerOffMessage;
    render();
}

void BibleApp::renderPowerOffConfirm(Gfx& g, const ThemeColors& t) {
    int W = g.width(), H = g.height();
    g.clear(t.bg);
    renderTopBar(g, t, "Power Off", true, true);

    const bool land = (W > H);
    const int pad = 16;
    const int card_y = land ? 68 : 96;
    const int card_h = land ? 150 : 196;
    Rect card{pad, card_y, W - pad * 2, card_h};
    g.fillRoundRect(card.x, card.y, card.w, card.h, 12, t.surface);
    g.drawRoundRect(card.x, card.y, card.w, card.h, 12, t.accent);

    if (land) {
        g.drawTextCentered(font_ui_lg, {card.x + 12, card.y + 14, card.w - 24, 32},
                           "Power off Bible?", t.text);
        g.drawTextCentered(font_ui_md, {card.x + 12, card.y + 52, card.w - 24, 28},
                           "Press RESET to turn back on.", t.accent);
        g.drawTextCentered(font_ui_sm, {card.x + 12, card.y + 90, card.w - 24, 22},
                           "Battery still drains slowly while off.", t.text_muted);
        g.drawTextCentered(font_ui_sm, {card.x + 12, card.y + 114, card.w - 24, 22},
                           "Unplug battery for long storage.", t.text_muted);
    } else {
        g.drawIcon(IconId::Power, W / 2, card.y + 30, 26, t.accent);
        g.drawTextCentered(font_ui_lg, {card.x + 10, card.y + 52, card.w - 20, 32},
                           "Power off Bible?", t.text);
        g.drawTextCentered(font_ui_md, {card.x + 10, card.y + 92, card.w - 20, 28},
                           "Press RESET to turn back on.", t.accent);
        g.drawTextCentered(font_ui_sm, {card.x + 10, card.y + 132, card.w - 20, 22},
                           "Battery still drains slowly while off.", t.text_muted);
        g.drawTextCentered(font_ui_sm, {card.x + 10, card.y + 156, card.w - 20, 22},
                           "Unplug battery for long storage.", t.text_muted);
    }

    const int gap = 14;
    const int bw = (W - pad * 2 - gap) / 2;
    const int bh = land ? 58 : 64;
    const int by = land ? (card_y + card_h + 18) : (card_y + card_h + 32);

    Rect rCancel{pad, by, bw, bh};
    g.drawButton(rCancel, "Cancel", font_ui_lg, t.surface_alt, t.border, t.text,
                 pressed_btn_id_ == BTN_POWER_CANCEL, t.surface_press, 12);
    addHit(BTN_POWER_CANCEL, rCancel);

    Rect rConfirm{pad + bw + gap, by, W - pad * 2 - gap - bw, bh};
    g.drawButton(rConfirm, "Power Off", font_ui_lg, t.accent, t.accent, t.accent_text,
                 pressed_btn_id_ == BTN_POWER_CONFIRM, t.surface_press, 12);
    addHit(BTN_POWER_CONFIRM, rConfirm);
}

void BibleApp::renderPowerOffMessage(Gfx& g, const ThemeColors&) {
    int W = g.width(), H = g.height();
    g.clear(0x0000);
    g.drawTextCentered(font_ui_lg, {12, H / 2 - 34, W - 24, 34}, "Bible is off.", 0xFFFF);
    g.drawTextCentered(font_ui_md, {12, H / 2 + 8, W - 24, 30}, "Press RESET to turn on.", 0xFFFF);
}

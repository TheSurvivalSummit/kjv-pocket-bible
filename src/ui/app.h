#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "../platform/hal.h"
#include "../core/bible_data.h"
#include "../core/search_engine.h"
#include "../core/user_data.h"
#include "../core/reading_plan.h"
#include "gfx.h"
#include "theme.h"

enum class Screen : uint8_t {
    Splash,
    MissingSD,
    Home,
    BookGrid,
    ChapterGrid,
    VerseGrid,
    TypeRef,
    Reading,
    Search,
    Bookmarks,
    ReadingPlan,
    Settings,
    NoteEditor,
    About,
    PowerOffConfirm,
    PowerOffMessage
};

struct PageLine {
    int y = 0;
    int h = 0;
    uint8_t verse_num = 0;   // 0 for chapter heading
    bool is_heading = false;
    struct Span {
        int x = 0;
        bool italic = false;
        bool red = false;
        bool superscript = false;
        std::string text;
    };
    std::vector<Span> spans;
};

struct ReaderPage {
    std::vector<PageLine> lines;
    uint8_t first_verse = 1;
    uint8_t last_verse = 1;
};

class BibleApp {
public:
    explicit BibleApp(HAL& hal);

    bool init();
    void tick();
    void render();

    // Direct navigation helpers (used by UI and simulator/tests)
    void openScreen(Screen s);
    void jumpTo(const BibleRef& ref, bool highlight_target = true, bool push_history = true);
    void runSearchQuery(const std::string& q, SearchFilter f = SearchFilter::All);
    void setTheme(ThemeId t);
    void setFontSize(uint8_t sz);
    void setRedLetter(bool on);
    void setLandscape(bool ls);
    void setBrightness(uint8_t pct);
    void toggleBrightnessOverlay(bool show);

    // Touch injection for simulator & tests
    void handleTouch(bool down, int x, int y);
    // cancelled = the driver forced the release; drop the gesture, do not tap.
    void handleTouch(bool down, int x, int y, bool cancelled);
    void handleTouch(bool down, int x, int y, bool cancelled, bool up_confirmed);
    void tap(int x, int y);
    void swipe(int x0, int y0, int x1, int y1);

    Screen currentScreen() const { return screen_; }
    bool isPowerOffPending() const { return power_off_pending_; }
    const std::vector<ReaderPage>& readerPages() const { return pages_; }
    int readerPageIndex() const { return page_idx_; }
    uint8_t highlightedTarget() const { return highlight_target_verse_; }

    BibleData& bible() { return bible_; }
    SearchEngine& search() { return search_; }
    UserData& user() { return user_; }
    const SearchResult& lastSearch() const { return search_res_; }

private:
    HAL& hal_;
    BibleData bible_;
    SearchEngine search_;
    UserData user_;

    Screen screen_ = Screen::Splash;
    Screen prev_screen_ = Screen::Home;
    uint32_t splash_start_ms_ = 0;
    uint32_t last_activity_ms_ = 0;
    uint32_t boot_ms_ = 0;
    Screen logged_screen_ = Screen::Splash;
    bool logged_screen_valid_ = false;
    bool dimmed_ = false;
    bool sleeping_ = false;
    Screen power_off_return_screen_ = Screen::Home;
    bool power_off_pending_ = false;
    uint32_t power_off_shown_ms_ = 0;
    bool dirty_ = true;
    const char* sd_problem_ = "";
    uint32_t last_sd_retry_ms_ = 0;
    uint32_t last_sd_check_ms_ = 0;
    bool votd_cached_ = false;
    std::string votd_plain_;
    BibleRef votd_ref_{};

    // Touch gesture tracking
    bool touch_was_down_ = false;
    bool touch_suppress_ = false;   // ignore input until the finger lifts after a cancelled gesture
    // Taps fire immediately on the first release. Contact that returns within
    // kReleaseDebounceMs after the action, save and redraw finished is ignored
    // until the finger lifts.
    static constexpr uint32_t kReleaseDebounceMs = 30;
    bool release_guard_ = false;
    bool bounce_down_ = false;
    bool release_guard_refresh_ = false;
    uint32_t release_pending_ms_ = 0;
    void finishTouchRelease();
    int touch_start_x_ = 0, touch_start_y_ = 0;
    int touch_cur_x_ = 0, touch_cur_y_ = 0;
    int pressed_btn_id_ = -1;

    // Navigation state
    uint8_t nav_testament_ = 0;   // 0=OT, 1=NT
    int nav_book_page_ = 0;
    uint8_t nav_book_ = 0;
    int nav_ch_page_ = 0;
    uint8_t nav_chapter_ = 1;
    int nav_v_page_ = 0;

    // Reader state
    uint8_t loaded_book_ = 255;
    uint8_t loaded_chapter_ = 0;
    std::vector<Verse> chapter_verses_;
    std::vector<ReaderPage> pages_;
    int page_idx_ = 0;
    uint8_t jump_anchor_ = 0; // Verse around which the current chapter was repaginated
    uint8_t highlight_target_verse_ = 0; // "Follow the Pastor" golden highlight
    uint8_t selected_verse_ = 0;         // Verse action bar open when > 0
    bool show_brightness_bar_ = false;

    // Type-reference & Search & Note input state
    std::string input_buf_;
    bool kbd_digits_ = false;
    SearchFilter search_filter_ = SearchFilter::All;
    SearchResult search_res_;
    int search_scroll_ = 0;
    bool search_show_kbd_ = true;

    // Bookmarks tab: 0=Bookmarks, 1=Highlights, 2=Notes
    int bm_tab_ = 0;
    int bm_scroll_ = 0;

    // Settings scroll
    int settings_page_ = 0;

    // Reading plan: which plan (index into the plan table) and chapter page within the day
    uint8_t plan_index_ = 0;
    int plan_page_ = 0;

    // Note editing target
    BibleRef note_ref_{0, 1, 1};

    // Hit-test buttons collected during render (for crisp press feedback & clean dispatch)
    struct HitBtn {
        int id;
        Rect r;
    };
    std::vector<HitBtn> hit_btns_;
    void addHit(int id, const Rect& r) { hit_btns_.push_back({id, r}); }
    int findHit(int x, int y) const;

    // Pagination & layout
    void loadCurrentChapter();
    void paginateChapter();
    void focusVerse(uint8_t v);
    void goToPageForVerse(uint8_t v);
    void nextPage();
    void prevPage();
    const AAFont& readingFont(bool italic) const;
    const AAFont& supFont() const;

    // Screen renderers
    void renderSplash(Gfx& g, const ThemeColors& t);
    void renderMissingSD(Gfx& g, const ThemeColors& t);
    void renderHome(Gfx& g, const ThemeColors& t);
    void renderBookGrid(Gfx& g, const ThemeColors& t);
    void renderChapterGrid(Gfx& g, const ThemeColors& t);
    void renderVerseGrid(Gfx& g, const ThemeColors& t);
    void renderTypeRef(Gfx& g, const ThemeColors& t);
    void renderReading(Gfx& g, const ThemeColors& t);
    void renderSearch(Gfx& g, const ThemeColors& t);
    void renderBookmarks(Gfx& g, const ThemeColors& t);
    void renderReadingPlan(Gfx& g, const ThemeColors& t);
    void renderSettings(Gfx& g, const ThemeColors& t);
    void renderNoteEditor(Gfx& g, const ThemeColors& t);
    void renderAbout(Gfx& g, const ThemeColors& t);
    void renderPowerOffConfirm(Gfx& g, const ThemeColors& t);
    void renderPowerOffMessage(Gfx& g, const ThemeColors& t);
    void openPowerOffConfirm(Screen return_screen);
    void beginPowerOff();
    void scrollAbout(int direction);
    int about_page_ = 0;
    void renderTopBar(Gfx& g, const ThemeColors& t, const char* title, bool show_back = true, bool show_home = true);
    void renderKeyboard(Gfx& g, const ThemeColors& t, int y0, bool allow_quotes, const char* go_label);

    void onButtonTap(int id, int tap_x, int tap_y);
    void onTapRelease(int x, int y);
    void onSwipe(int dx, int dy);
    void wakeIfNeeded();
};

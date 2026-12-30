#include "../src/platform/hal_sim.h"
#include "../src/ui/app.h"
#include <cstdio>
#include <string>
#include <cstdlib>
#include <filesystem>
#include <vector>

static std::string projectRoot() {
    std::error_code ec;
    if (const char* env = std::getenv("KJV_PROJECT_ROOT")) return env;
    std::vector<std::filesystem::path> starts;
#ifdef KJV_BUILD_ROOT
    starts.push_back(KJV_BUILD_ROOT);
#endif
    starts.push_back(std::filesystem::current_path(ec));
    auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec) starts.push_back(exe.parent_path());
    ec.clear();
    starts.push_back(std::filesystem::absolute(__FILE__, ec).parent_path());
    for (auto d : starts) {
        while (!d.empty()) {
            if (std::filesystem::exists(d / "platformio.ini") && std::filesystem::exists(d / "sd/kjv/kjv.bin"))
                return d.lexically_normal().string();
            auto parent = d.parent_path();
            if (parent == d) break;
            d = parent;
        }
    }
    return ".";
}

int main() {
    const std::string sd_root = projectRoot() + "/sd";
    const std::string out_dir = projectRoot() + "/screenshots";

    SimHAL hal(sd_root, true);
    hal.setDayOfYear(1); // Psalm 23:1 as Verse of the Day
    BibleApp app(hal);
    if (!app.init()) {
        std::fprintf(stderr, "Failed to initialize BibleApp from %s\n", sd_root.c_str());
        return 1;
    }

    auto snap = [&](const char* fname) {
        app.render();
        std::string p = out_dir + "/" + fname;
        if (!hal.savePNG(p)) {
            std::fprintf(stderr, "Failed to save %s\n", p.c_str());
        } else {
            std::printf("Saved %s (%dx%d)\n", p.c_str(), hal.width(), hal.height());
        }
    };

    // The saved state on the SD card may carry a landscape preference from earlier runs.
    // Screenshots 01-13 and 15-17 must be portrait.
    app.setLandscape(false);
    app.user().settings.landscape = false;

    // 1. Splash screen (Sepia default)
    snap("01_splash.png");

    // Seed realistic bookmarks, highlights & a note for a lived-in demo
    app.user().bookmarks.clear();
    app.user().highlights.clear();
    app.user().notes.clear();
    app.user().toggleBookmark({42, 3, 16});   // John 3:16
    app.user().toggleBookmark({18, 23, 1});   // Psalm 23:1
    app.user().toggleBookmark({45, 13, 13});  // 1 Cor 13:13
    app.user().toggleBookmark({49, 4, 13});   // Philippians 4:13
    app.user().setHighlight({18, 23, 4}, HighlightColor::Gold);
    app.user().setHighlight({42, 3, 16}, HighlightColor::Gold);
    app.user().setNote({42, 3, 16}, "Sunday sermon: God's love for the whole world");
    app.user().last_pos = {18, 23, 1};

    // 2. Home screen (Sepia)
    app.openScreen(Screen::Home);
    snap("02_home.png");

    // 3. Book Grid (OT)
    app.openScreen(Screen::BookGrid);
    snap("03_book_grid.png");

    // 4. Chapter Grid (Psalms — 150 chapters, large-button grid!)
    app.tap(160, 260); // open any book then jump to Psalms chapter grid cleanly via nav
    app.jumpTo({18, 23, 1}, false, false);
    app.tap(160, 26); // tap title pill in reading view -> opens ChapterGrid for Psalms!
    snap("04_chapter_grid.png");

    // 5. Reading view — Day theme, Large font, Psalm 23 (with italics & target highlight!)
    app.setTheme(ThemeId::Day);
    app.setFontSize(2); // Large (default)
    app.jumpTo({18, 23, 1}, true, true);
    snap("05_reading_day_psalm23.png");

    // 6. Reading view — Sepia theme, Large font, John 3:16 (Red-Letter words of Christ + target highlight!)
    app.setTheme(ThemeId::Sepia);
    app.setRedLetter(true);
    app.setFontSize(2);
    app.jumpTo({42, 3, 16}, true, true);
    snap("06_reading_sepia_john316.png");

    // 7. Reading view — Night (True Dark Sanctuary) theme, X-Large font, John 3:16
    app.setTheme(ThemeId::Night);
    app.setFontSize(3); // X-Large
    app.jumpTo({42, 3, 16}, true, false);
    snap("07_reading_night_xlarge.png");

    // 8. Reading view — Medium font + Quick Sanctuary Brightness overlay
    app.setTheme(ThemeId::Sepia);
    app.setFontSize(1); // Medium
    app.jumpTo({18, 23, 1}, false, false);
    app.toggleBrightnessOverlay(true);
    snap("08_reading_medium_brightness.png");
    app.toggleBrightnessOverlay(false);

    // 9. Search results: "faith hope charity"
    app.setFontSize(2);
    app.runSearchQuery("faith hope charity", SearchFilter::All);
    snap("09_search_faith_hope_charity.png");

    // 10. Phrase search: "\"for god so loved\""
    app.runSearchQuery("\"for god so loved\"", SearchFilter::All);
    snap("10_search_phrase.png");

    // 11. Bookmarks screen
    app.openScreen(Screen::Bookmarks);
    snap("11_bookmarks.png");

    // 12. Settings screen
    app.openScreen(Screen::Settings);
    snap("12_settings.png");

    // 13. Type Reference ("Follow the Pastor" — jn 3 16)
    app.openScreen(Screen::TypeRef);
    // Simulate typing "jn 3 16" by tapping keys or setting state: let's just tap Home -> Go To -> Type Ref
    // Actually let's test real key taps for "j" "n" " " "123" "3" " " "1" "6"
    // Better: render clean TypeRef screen
    snap("13_typeref.png");

    // 14. Landscape mode (480x320) reading John 3:16 in Night theme
    app.setTheme(ThemeId::Night);
    app.setLandscape(true);
    app.jumpTo({42, 3, 16}, true, false);
    snap("14_reading_landscape.png");

    // Restore default portrait Sepia clean state on SD
    app.setLandscape(false);
    app.setTheme(ThemeId::Sepia);
    app.setFontSize(2);
    app.user().last_pos = {18, 23, 1};
    app.user().save(hal);

    hal.advanceMs(1500);
    app.tick();
    app.setLandscape(false);
    app.setTheme(ThemeId::Sepia);
    app.openScreen(Screen::Settings);
    snap("15_settings_with_about.png");
    app.tap(60, 448);
    if (app.currentScreen() != Screen::About) {
        std::fprintf(stderr, "Could not open About screen\n");
        return 1;
    }
    snap("16_about_licenses.png");
    for (int i = 0; i < 30; ++i) app.tap(252, 444);
    snap("17_about_licenses_last.png");
    app.setLandscape(true);
    app.openScreen(Screen::Settings);
    app.openScreen(Screen::About);
    snap("18_about_licenses_landscape.png");
    app.setLandscape(false);

    return 0;
}

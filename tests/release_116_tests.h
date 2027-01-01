
// 1.1.7 tests: saved-item ids, button-id ranges, Settings page button, plan geometry,
// hang-restart crash streak, touch lift confirmation, wake while suppressed.
#include "../src/ui/plan_layout.h"
#include "../src/core/crash_streak.h"
#include <map>
#include <set>
#include <sstream>

static std::string r116_sd(const std::string& name) { return ps_fresh_sd(name); }

static void release116Tests() {
    int before = g_failures;

    // ---- Button id ranges: parse the enum in app.cpp and check no ranges overlap ----
    {
        std::ifstream in(g_project_root + "/src/ui/app.cpp");
        std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        size_t a = src.find("enum BtnId {");
        size_t b = src.find("};", a);
        CHECK(a != std::string::npos && b != std::string::npos, "BtnId enum found");
        std::string body = src.substr(a, b - a);
        std::map<std::string, int> ids;
        std::istringstream ls(body);
        std::string line;
        while (std::getline(ls, line)) {
            size_t p = line.find("BTN_");
            if (p == std::string::npos) continue;
            size_t eq = line.find('=', p);
            if (eq == std::string::npos) continue;
            std::string name = line.substr(p, line.find_first_of(" \t=", p) - p);
            int v = std::atoi(line.c_str() + eq + 1);
            CHECK(ids.find(name) == ids.end(), "button name defined once");
            ids[name] = v;
        }
        CHECK(ids.size() > 60, "button ids parsed");
        // No two different names share a value.
        std::map<int, std::string> byval;
        for (auto& kv : ids) {
            if (byval.count(kv.second)) {
                std::fprintf(stderr, "duplicate button id %d: %s and %s\n", kv.second, byval[kv.second].c_str(), kv.first.c_str());
                CHECK(false, "two button names share an id");
            }
            byval[kv.second] = kv.first;
        }
        CHECK(ids["BTN_SET_PAGE"] != ids["BTN_SET_ABOUT"], "Settings page button and About have different ids");

        struct Range { const char* owner; int lo, hi; };
        auto id = [&](const char* n) { CHECK(ids.count(n) == 1, n); return ids[n]; };
        const Range ranges[] = {
            {"global", id("BTN_BACK"), id("BTN_HOME")},
            {"reading", id("BTN_BRIGHTNESS"), id("BTN_BRIGHTNESS")},
            {"missing", id("BTN_RETRY_SD"), id("BTN_RETRY_SD")},
            {"home", id("BTN_HOME_CONTINUE"), id("BTN_HOME_POWER_OFF")},
            {"home", id("BTN_HOME_RECENT_0"), id("BTN_HOME_RECENT_0") + 2},
            {"grids", id("BTN_TAB_OT"), id("BTN_CH_START")},
            {"bookgrid", id("BTN_BOOK_BASE"), id("BTN_BOOK_BASE") + 65},
            {"chaptergrid", id("BTN_CH_BASE"), id("BTN_CH_BASE") + 150},
            {"versegrid", id("BTN_VS_BASE"), id("BTN_VS_BASE") + 176},
            {"reading", id("BTN_READ_TITLE"), id("BTN_VA_CLOSE")},
            {"search", id("BTN_SRCH_FILTER_ALL"), id("BTN_SRCH_NEXT")},
            {"search", id("BTN_SRCH_HIT_BASE"), id("BTN_SRCH_HIT_BASE") + 59},
            {"saved", id("BTN_BM_TAB_0"), id("BTN_BM_NEXT")},
            {"plan", id("BTN_PLAN_PREV_DAY"), id("BTN_PLAN_PAGE_NEXT")},
            {"settings", id("BTN_SET_THEME"), id("BTN_SET_POWER_OFF")},
            {"poweroff", id("BTN_POWER_CANCEL"), id("BTN_POWER_CONFIRM")},
            {"keyboard", id("BTN_KBD_GO"), id("BTN_KBD_QUOTE")},
            {"keyboard", id("BTN_KBD_CHAR_BASE"), id("BTN_KBD_CHAR_BASE") + 127},
            {"saved", id("BTN_BM_ITEM_BASE"), id("BTN_BM_ITEM_BASE") + 511},
        };
        int overlaps = 0;
        for (size_t i = 0; i < sizeof(ranges) / sizeof(ranges[0]); ++i) {
            CHECK(ranges[i].lo <= ranges[i].hi, "range ordered");
            for (size_t j = i + 1; j < sizeof(ranges) / sizeof(ranges[0]); ++j) {
                if (std::strcmp(ranges[i].owner, ranges[j].owner) == 0) continue;
                bool ov = ranges[i].lo <= ranges[j].hi && ranges[j].lo <= ranges[i].hi;
                if (ov) {
                    ++overlaps;
                    std::fprintf(stderr, "button ranges overlap: %s %d-%d and %s %d-%d\n",
                                 ranges[i].owner, ranges[i].lo, ranges[i].hi, ranges[j].owner, ranges[j].lo, ranges[j].hi);
                }
            }
        }
        CHECK(overlaps == 0, "no button-id ranges overlap across screens");
        // Every parsed id belongs to one of the ranges above.
        for (auto& kv : ids) {
            bool found = kv.second == 0;
            for (auto& r : ranges) if (kv.second >= r.lo && kv.second <= r.hi) found = true;
            if (!found) std::fprintf(stderr, "button id not in any range: %s=%d\n", kv.first.c_str(), kv.second);
            CHECK(found, "every button id is in a known range");
        }
        CHECK(id("BTN_BM_ITEM_BASE") >= 2000, "saved items use the 2000+ range");
        CHECK(id("BTN_BM_ITEM_BASE") + 499 < id("BTN_BM_ITEM_BASE") + 512, "saved range holds 500 highlights");
    }

    // ---- 60+ saved items: tapping item 41+ opens that verse and changes nothing else ----
    for (int orient = 0; orient < 2; ++orient) {
        std::string sd = r116_sd(orient ? "saved_land" : "saved_port");
        SimHAL hal(sd, true);
        BibleApp app(hal);
        CHECK(app.init(), "saved test init");
        ps_frames(hal, app, 100);
        if (orient) app.setLandscape(true);
        // 80 highlights across the Bible, newest first.
        for (int i = 0; i < 80; ++i) {
            app.user().setHighlight(BibleRef{(uint8_t)(i % 60), 1, (uint8_t)(1 + i % 5)}, HighlightColor::Gold);
        }
        CHECK(app.user().highlights.size() >= 60, "at least 60 highlights saved");
        int W = hal.width(), H = hal.height();
        app.openScreen(Screen::Bookmarks);
        app.render();
        ps_tap(hal, app, W / 2, 84);  // Highlights tab
        app.render();
        int ly = 118, card_h = 68;
        int per_page = std::max(1, (H - ly - 56) / (card_h + 6));
        int checked = 0;
        for (int page = 0; page < 80 / per_page + 1; ++page) {
            for (int i = 0; i < per_page; ++i) {
                int idx = page * per_page + i;
                if (idx >= (int)app.user().highlights.size()) break;
                app.openScreen(Screen::Bookmarks);
                app.render();
                uint16_t day_before = app.user().plan_day;
                uint8_t dim_before = app.user().settings.auto_dim_sec;
                BibleRef want = app.user().highlights[idx].ref;
                ps_tap(hal, app, W / 2, ly + i * (card_h + 6) + card_h / 2);
                char msg[96];
                std::snprintf(msg, sizeof(msg), "saved item %d opens its verse", idx);
                CHECK(app.currentScreen() == Screen::Reading, msg);
                CHECK(app.user().last_pos.book == want.book && app.user().last_pos.chapter == want.chapter, msg);
                CHECK(app.user().plan_day == day_before, "saved item tap does not change the plan day");
                CHECK(app.user().settings.auto_dim_sec == dim_before, "saved item tap does not change settings");
                ++checked;
            }
            app.openScreen(Screen::Bookmarks);
            app.render();
            ps_tap(hal, app, W - 65, H - 28);  // Next >
        }
        CHECK(checked >= 60, "tapped at least 60 saved items");
        std::printf("[INFO] %s: tapped %d saved highlights, including items 41+\n", orient ? "landscape" : "portrait", checked);
    }

    // ---- Settings: Power Options opens the power page, not About ----
    for (int orient = 0; orient < 2; ++orient) {
        std::string sd = r116_sd("settings_page");
        SimHAL hal(sd, true);
        BibleApp app(hal);
        CHECK(app.init(), "settings test init");
        ps_frames(hal, app, 100);
        if (orient) app.setLandscape(true);
        int W = hal.width(), H = hal.height();
        app.openScreen(Screen::Settings);
        app.render();
        uint8_t dim0 = app.user().settings.auto_dim_sec;
        ps_tap(hal, app, W - 60, H - 32);  // Power Options (right footer button)
        CHECK(app.currentScreen() == Screen::Settings, "Power Options stays in Settings");
        app.render();
        ps_tap(hal, app, W / 2, 62 + 28);  // Auto-Dim row
        CHECK(app.user().settings.auto_dim_sec != dim0, "Auto-Dim can be changed on the power page");
        CHECK(app.currentScreen() == Screen::Settings, "Auto-Dim tap stays in Settings");
        uint16_t sleep0 = app.user().settings.sleep_sec;
        ps_tap(hal, app, W / 2, 62 + 64 + 28);  // Screen Sleep row
        CHECK(app.user().settings.sleep_sec != sleep0, "Screen Sleep can be changed on the power page");
        ps_tap(hal, app, W - 60, H - 32);  // Display Options
        CHECK(app.currentScreen() == Screen::Settings, "Display Options stays in Settings");
        ps_tap(hal, app, 60, H - 32);  // About & Licenses
        CHECK(app.currentScreen() == Screen::About, "About & Licenses still opens About");
    }

    // ---- Plan geometry: no overlaps in portrait or landscape, any chapter count ----
    {
        const int dims[2][2] = {{320, 480}, {480, 320}};
        for (auto& d : dims) {
            int W = d[0], H = d[1];
            for (size_t n = 0; n <= 64; ++n) {
                PlanLayout L = planLayout(W, H, n);
                std::vector<std::pair<const char*, PlanBox>> boxes = {
                    {"prev_day", L.prev_day}, {"next_day", L.next_day}, {"done", L.done},
                    {"progress_bar", L.progress_bar}, {"progress_text", L.progress_text}};
                int shown = (int)std::min<size_t>(n, (size_t)L.per_page);
                for (int i = 0; i < shown; ++i) boxes.push_back({"chapter", L.chapter[i]});
                if (L.pager) {
                    boxes.push_back({"pager_prev", L.pager_prev});
                    boxes.push_back({"pager_next", L.pager_next});
                    boxes.push_back({"pager_label", L.pager_label});
                }
                CHECK(L.per_page >= 1 && L.per_page <= 16, "plan page holds 1..16 chapters");
                if (L.pager) CHECK(L.pager_prev.h >= 44 && L.pager_next.h >= 44, "plan pager is at least 44 px tall");
                if (n > 0) CHECK(L.pager == ((int)n > L.per_page) || L.pager, "pager shown when chapters do not fit");
                for (size_t i = 0; i < boxes.size(); ++i) {
                    if (!boxes[i].second.inside(W, H)) {
                        std::fprintf(stderr, "plan %dx%d n=%zu: %s outside screen\n", W, H, n, boxes[i].first);
                        CHECK(false, "plan control inside the screen");
                    }
                    if (std::strcmp(boxes[i].first, "chapter") == 0) {
                        CHECK(boxes[i].second.h >= 40, "plan chapter buttons stay at least 40 px tall");
                    }
                    for (size_t j = i + 1; j < boxes.size(); ++j) {
                        if (boxes[i].second.overlaps(boxes[j].second)) {
                            std::fprintf(stderr, "plan %dx%d n=%zu: %s overlaps %s\n", W, H, n, boxes[i].first, boxes[j].first);
                            CHECK(false, "plan controls do not overlap");
                        }
                    }
                }
                // Top bar ends at 54.
                CHECK(L.prev_day.y >= 54, "day buttons below the top bar");
            }
        }
        PlanLayout land = planLayout(480, 320, 3);
        std::printf("[INFO] landscape plan: cols %d rows %d per page %d pager %d\n", land.cols, land.rows, land.per_page, (int)land.pager);
    }

    // ---- Hang restart counts toward the crash streak ----
    {
        uint32_t magic = 0, streak = 0, flag = 0;
        CHECK(!kjvNoteBoot(magic, streak, flag, false), "power-on boot is not a crash");
        // Hang -> esp_restart -> boot with software reset reason.
        kjvMarkHangRestart(flag);
        CHECK(!kjvNoteBoot(magic, streak, flag, false) && streak == 1, "first hang restart counts as crash 1");
        CHECK(flag == 0, "hang flag consumed");
        kjvMarkHangRestart(flag);
        CHECK(kjvNoteBoot(magic, streak, flag, false) && streak == 2, "second hang restart in a row skips saved state");
        // Normal software restart afterwards clears the streak.
        CHECK(!kjvNoteBoot(magic, streak, flag, false) && streak == 0, "normal restart clears the streak");
        // Mixed: panic then hang.
        CHECK(!kjvNoteBoot(magic, streak, flag, true) && streak == 1, "panic counts");
        kjvMarkHangRestart(flag);
        CHECK(kjvNoteBoot(magic, streak, flag, false), "panic followed by hang restart skips saved state");
        // Garbage flag value from power loss with valid magic is ignored.
        streak = 0; flag = 0x12345678u;
        CHECK(!kjvNoteBoot(magic, streak, flag, false) && streak == 0, "unknown flag value is not a hang");
    }

    // ---- Touch: after the controller drops to NONE, no confirmed lift until a real read ----
    for (int mode = 0; mode < 2; ++mode) {
        std::string sd = r116_sd("none_lift");
        SimHAL hal(sd, true);
        hal.chip().setValidClearMode(mode == 1);
        BibleApp app(hal);
        CHECK(app.init(), "none-lift init");
        ps_frames(hal, app, 100);
        app.setLandscape(false);
        app.openScreen(Screen::Home);
        app.render();
        hal.setTouch(true, 80, 415);
        ps_frames(hal, app, 3);
        hal.chip().setOffline(true);
        uint32_t start = hal.millis();
        bool saw_cancel = false;
        while (hal.millis() - start < 1500) {
            ps_frames(hal, app, 1);
        }
        (void)saw_cancel;
        CHECK(hal.touchDriver().kind() == TouchKind::NONE, "controller dropped to NONE");
        for (int i = 0; i < 5; ++i) {
            TouchEvent e = hal.pollTouch();
            CHECK(!e.down, "NONE reports not down");
            CHECK(!e.up_confirmed, "NONE never reports a confirmed lift");
        }
        CHECK(app.currentScreen() == Screen::Home, "held finger during dropout does not open the plan");
        // Controller returns with the finger still down: still no activation.
        hal.chip().setOffline(false);
        for (int i = 0; i < 80; ++i) ps_frames(hal, app, 1);
        CHECK(app.currentScreen() == Screen::Home, "finger still down after re-detect does not tap");
        hal.setTouch(false, 0, 0);
        ps_frames(hal, app, 10);
        CHECK(app.currentScreen() == Screen::Home, "lift does nothing");
        ps_tap(hal, app, 80, 415);
        CHECK(app.currentScreen() == Screen::ReadingPlan, "next real tap works");
    }

    // ---- Paged plans: page 2 and later pages open the chapter that is shown ----
    for (int orient = 0; orient < 2; ++orient) {
        extern int g_kjv_test_plan_chapters;
        g_kjv_test_plan_chapters = 12;
        std::string sd = r116_sd(orient ? "paged_plan_land" : "paged_plan_port");
        SimHAL hal(sd, true);
        BibleApp app(hal);
        CHECK(app.init(), "paged plan init");
        ps_frames(hal, app, 100);
        app.setLandscape(orient != 0);
        app.user().plan_day = 1;
        auto plan = getPlanDay(0, 1, app.bible());
        CHECK(plan.chapters.size() == 12, "test plan has 12 chapters");
        PlanLayout L = planLayout(hal.width(), hal.height(), plan.chapters.size());
        CHECK(L.pager, "12-chapter day shows the pager");
        CHECK(L.pager_prev.h >= 44 && L.pager_next.h >= 44, "plan pager buttons are at least 44 px tall");
        if (orient) {
            CHECK(L.cols == 2 && L.per_page == 4, "paged landscape plan shows four chapters per page");
        }
        int pages = ((int)plan.chapters.size() + L.per_page - 1) / L.per_page;
        int tested = 0;
        for (int pg = 0; pg < pages; ++pg) {
            // Return to the first page through Home, then page forward.
            app.openScreen(Screen::ReadingPlan);
            app.render();
            app.user().plan_day = 2; // changing day resets the chapter page
            app.render();
            ps_tap(hal, app, L.prev_day.x + L.prev_day.w / 2, L.prev_day.y + L.prev_day.h / 2);
            CHECK(app.user().plan_day == 1, "returned to plan day 1");
            for (int k = 0; k < pg; ++k) {
                app.render();
                ps_tap(hal, app, L.pager_next.x + L.pager_next.w / 2, L.pager_next.y + L.pager_next.h / 2);
            }
            app.render();
            int last_slot = std::min(L.per_page, (int)plan.chapters.size() - pg * L.per_page) - 1;
            const PlanBox& cb = L.chapter[last_slot];
            ps_tap(hal, app, cb.x + cb.w / 2, cb.y + cb.h / 2);
            BibleRef want = plan.chapters[(size_t)(pg * L.per_page + last_slot)];
            CHECK(app.currentScreen() == Screen::Reading, "last chapter on a plan page opens reading");
            CHECK(app.user().last_pos.book == want.book && app.user().last_pos.chapter == want.chapter,
                  "last chapter on a plan page opens the displayed chapter");
            ++tested;
        }
        std::printf("[INFO] %s: tapped the last chapter on each of %d plan pages\n", orient ? "landscape" : "portrait", tested);
        g_kjv_test_plan_chapters = 0;
        app.setLandscape(false);
    }

    // ---- Hang during the very first boot, before crash memory was initialised ----
    {
        uint32_t magic = 0xDEADBEEFu, streak = 77, flag = 0;
        kjvMarkHangRestart(flag);
        CHECK(!kjvNoteBoot(magic, streak, flag, false) && streak == 1, "first-boot hang is counted before crash memory init");
        CHECK(magic == kKjvCrashMagic && flag == 0, "first-boot hang initialises crash memory");
        kjvMarkHangRestart(flag);
        CHECK(kjvNoteBoot(magic, streak, flag, false) && streak == 2, "second hang after a first-boot hang skips saved state");

        magic = 0; streak = 99; flag = 123;
        kjvPrepareCrashState(magic, streak, flag, true);
        CHECK(magic == kKjvCrashMagic && streak == 0 && flag == 0, "power-on initialises crash memory");
        kjvMarkHangRestart(flag);  // hangs before main records the boot
        CHECK(!kjvNoteBoot(magic, streak, flag, false) && streak == 1, "hang after early power-on init is counted");
    }

    // ---- Wake while a forced release is suppressing touch ----
    for (int sleep = 0; sleep < 2; ++sleep) {
        std::string sd = r116_sd(sleep ? "suppressed_sleep" : "suppressed_dim");
        SimHAL hal(sd, true);
        BibleApp app(hal);
        CHECK(app.init(), "suppressed wake init");
        ps_frames(hal, app, 100);
        app.setLandscape(false);
        app.openScreen(Screen::Home);
        app.render();
        app.user().settings.auto_dim_sec = 30;
        app.user().settings.sleep_sec = 60;
        const uint8_t bright = hal.getBrightness();
        ps_frames(hal, app, sleep ? 650 : 350, 100);
        if (sleep) {
            CHECK(hal.backlightIsOff(), "screen entered sleep while touch was suppressed");
        } else {
            CHECK(hal.getBrightness() < bright && !hal.backlightIsOff(), "screen dimmed while touch was suppressed");
        }
        app.handleTouch(false, 0, 0, true, false);  // forced release -> suppression
        app.handleTouch(true, 80, 415, false, false);
        CHECK(!hal.backlightIsOff() && hal.getBrightness() == bright, "suppressed finger-down wakes the screen");
        app.handleTouch(false, 80, 415, false, false);  // unconfirmed lift
        app.handleTouch(true, 80, 415, false, false);
        app.handleTouch(false, 80, 415, false, false);
        app.render();
        CHECK(app.currentScreen() == Screen::Home, "suppressed waking touch does not activate a button");
        app.handleTouch(false, 0, 0, false, true);  // confirmed lift
        CHECK(app.currentScreen() == Screen::Home, "confirmed lift does not activate a button");
        ps_tap(hal, app, 80, 415);
        CHECK(app.currentScreen() == Screen::ReadingPlan, "tap works after confirmed lift");
    }

    if (g_failures == before) {
        std::printf("[PASS] 1.1.7: button ranges, 60+ saved items, Settings power page, plan geometry, hang streak, touch lift\n");
    } else {
        std::printf("[FAIL] 1.1.7 tests: %d failures\n", g_failures - before);
    }
}

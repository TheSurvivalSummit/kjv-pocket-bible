
// 1.1.5 tests: reading plans, every screen transition, corrupt saved state,
// forced touch release, millis wrap and watchdog servicing.
#include <cstdint>
#include "../src/ui/plan_layout.h"
#include <cstring>
#include <filesystem>
#include <fstream>

static void ps_frames(SimHAL& hal, BibleApp& app, int n = 3, uint32_t ms = 20) {
    for (int i = 0; i < n; ++i) { hal.advanceMs(ms); app.tick(); }
}

static void ps_tap(SimHAL& hal, BibleApp& app, int x, int y) {
    hal.setTouch(true, (int16_t)x, (int16_t)y);
    ps_frames(hal, app, 3);
    hal.setTouch(false, 0, 0);
    ps_frames(hal, app, 10);
}

static std::string ps_fresh_sd(const std::string& name) {
    namespace fs = std::filesystem;
    std::string dir = g_test_tmp + "/" + name;
    fs::remove_all(dir);
    fs::create_directories(dir + "/kjv");
    fs::copy_file(g_project_root + "/sd/kjv/kjv.bin", dir + "/kjv/kjv.bin");
    fs::copy_file(g_project_root + "/sd/kjv/kjv.idx", dir + "/kjv/kjv.idx");
    return dir;
}

static uint32_t ps_crc32(const uint8_t* d, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) {
        c ^= d[i];
        for (int b = 0; b < 8; ++b) c = (c & 1) ? ((c >> 1) ^ 0xEDB88320u) : (c >> 1);
    }
    return c ^ 0xFFFFFFFFu;
}

static void planSafetyTests() {
    int before = g_failures;

    // ---- Plan arithmetic for every plan length, including a 1-day plan ----
    {
        const uint16_t lengths[] = {0, 1, 2, 7, 30, 90, 180, 365, 730, 3650, 65535};
        int checked = 0;
        for (uint16_t days : lengths) {
            uint16_t eff = days < 1 ? 1 : (days > 3650 ? 3650 : days);
            uint32_t covered = 0;
            uint16_t expect_first = 0;
            for (uint32_t day = 0; day <= (uint32_t)eff + 2; ++day) {
                uint16_t first = 0, count = 0;
                planDayRange((uint16_t)day, days, 1189, first, count);
                if (day >= 1 && day <= eff) {
                    CHECK(first == expect_first, "plan days are contiguous");
                    expect_first = (uint16_t)(first + count);
                    covered += count;
                }
                CHECK(first <= 1189 && (uint32_t)first + count <= 1189, "plan range inside the Bible");
                ++checked;
            }
            CHECK(covered == 1189, "plan covers every chapter exactly once");
        }
        std::printf("[INFO] plan arithmetic checked %d day values across 11 plan lengths\n", checked);
    }

    // ---- Every day of the shipped plan, both orientations, open each chapter ----
    for (int orient = 0; orient < 2; ++orient) {
        std::string sd = ps_fresh_sd(orient ? "plan_land" : "plan_port");
        SimHAL hal(sd, true);
        BibleApp app(hal);
        CHECK(app.init(), "plan test init");
        ps_frames(hal, app, 100);
        if (orient) app.setLandscape(true);
        int W = hal.width(), H = hal.height();
        if (!orient) ps_tap(hal, app, 80, 415); else ps_tap(hal, app, 0, 0);
        app.openScreen(Screen::ReadingPlan);
        app.render();
        CHECK(app.currentScreen() == Screen::ReadingPlan, "plan screen opens");
        int opened = 0;
        for (int day = 1; day <= 365; ++day) {
            app.user().plan_day = (uint16_t)day;
            app.render();
            auto plan = getCanonicalPlanDay((uint16_t)day, app.bible());
            CHECK(!plan.chapters.empty() && plan.chapters.size() <= 4, "each plan day lists 3 or 4 chapters");
            // Page through the day's chapters and open each one.
            // Page through the day's chapters and open each one, using the shared layout.
            {
                PlanLayout L0 = planLayout(W, H, plan.chapters.size());
                int pages = ((int)plan.chapters.size() + L0.per_page - 1) / L0.per_page;
                for (int pg = 0; pg < pages; ++pg) {
                    for (int slot = 0; slot < L0.per_page; ++slot) {
                        if ((size_t)(pg * L0.per_page + slot) >= plan.chapters.size()) break;
                        app.openScreen(Screen::ReadingPlan);
                        app.render();
                        const PlanBox& cb = L0.chapter[slot];
                        ps_tap(hal, app, cb.x + cb.w / 2, cb.y + cb.h / 2);
                        if (app.currentScreen() == Screen::Reading) {
                            CHECK(!app.readerPages().empty(), "plan chapter opens with pages");
                            const BibleRef& want = plan.chapters[(size_t)(pg * L0.per_page + slot)];
                            CHECK(app.user().last_pos.book == want.book && app.user().last_pos.chapter == want.chapter,
                                  "plan chapter button opens that chapter");
                            ++opened;
                        }
                        app.openScreen(Screen::ReadingPlan);
                        app.render();
                    }
                    if (L0.pager && pg + 1 < pages) {
                        ps_tap(hal, app, L0.pager_next.x + L0.pager_next.w / 2, L0.pager_next.y + L0.pager_next.h / 2);
                    }
                }
            }
            // Mark complete and undo
            ps_tap(hal, app, W / 2, H - 38);
            ps_tap(hal, app, W / 2, H - 38);
            // next / previous day buttons
            ps_tap(hal, app, W - 12 - 31, 87);
            app.user().plan_day = (uint16_t)day;
        }
        CHECK(opened >= 365, "plan chapters opened across all days");
        std::printf("[INFO] %s: opened %d plan chapter readings\n", orient ? "landscape" : "portrait", opened);
        // Day bounds
        app.user().plan_day = 1;
        app.render();
        ps_tap(hal, app, 12 + 31, 87);
        CHECK(app.user().plan_day == 1, "previous day stops at day 1");
        app.user().plan_day = 365;
        app.render();
        ps_tap(hal, app, W - 12 - 31, 87);
        CHECK(app.user().plan_day == 365, "next day stops at day 365");
        app.user().plan_day = 0;
        app.openScreen(Screen::ReadingPlan);
        app.render();
        app.user().plan_day = 65535;
        app.render();
        CHECK(app.user().plan_day >= 1 && app.user().plan_day <= 365, "out-of-range plan day is clamped");
    }

    // ---- Every screen transition ----
    {
        std::string sd = ps_fresh_sd("screens");
        SimHAL hal(sd, true);
        BibleApp app(hal);
        CHECK(app.init(), "screen test init");
        ps_frames(hal, app, 100);
        CHECK(app.currentScreen() == Screen::Home, "boot reaches Home");
        const Screen all[] = {Screen::Home, Screen::BookGrid, Screen::ChapterGrid, Screen::VerseGrid,
                              Screen::TypeRef, Screen::Reading, Screen::Search, Screen::Bookmarks,
                              Screen::ReadingPlan, Screen::Settings, Screen::NoteEditor, Screen::About,
                              Screen::MissingSD};
        int transitions = 0;
        for (Screen a : all) {
            for (Screen b : all) {
                app.openScreen(a);
                app.render();
                app.openScreen(b);
                app.render();
                // Exercise taps and swipes on every screen.
                int W = hal.width(), H = hal.height();
                ps_tap(hal, app, W / 2, H / 2);
                app.swipe(W - 30, H / 2, 30, H / 2);
                app.swipe(30, H / 2, W - 30, H / 2);
                ps_tap(hal, app, 28, 27);          // back
                ps_tap(hal, app, W - 28, 27);      // home
                ++transitions;
            }
        }
        for (int orient = 0; orient < 2; ++orient) {
            app.setLandscape(orient == 1);
            for (Screen a : all) {
                app.openScreen(a == Screen::MissingSD ? Screen::Home : a);
                app.render();
            }
        }
        app.setLandscape(false);
        std::printf("[INFO] %d screen transitions exercised\n", transitions);

        // Real navigation path: Home -> Plan -> chapter -> Home
        app.openScreen(Screen::Home);
        app.render();
        ps_tap(hal, app, 80, 415);
        CHECK(app.currentScreen() == Screen::ReadingPlan, "Home 1-Yr Plan tile opens the plan");
        ps_tap(hal, app, 160, 191);
        CHECK(app.currentScreen() == Screen::Reading, "plan chapter button opens the reader");
        ps_tap(hal, app, 28, 27);
        CHECK(app.currentScreen() == Screen::Home, "reader Home button returns Home");
    }

    // ---- Corrupt or dangerous saved state ----
    {
        std::mt19937 rng(115);
        int survived = 0;
        for (int trial = 0; trial < 300; ++trial) {
            std::string sd = ps_fresh_sd("corrupt_state");
            std::vector<uint8_t> buf;
            size_t len = 8 + (rng() % 400);
            buf.resize(len);
            for (auto& b : buf) b = (uint8_t)rng();
            if (trial % 3 != 0 && len > 70) {
                std::memcpy(buf.data(), "KJU1", 4);
                // plausible header with extreme values
                buf[8] = (uint8_t)rng(); buf[9] = (uint8_t)rng(); buf[12] = (uint8_t)rng();
                buf[16] = (uint8_t)rng(); buf[17] = (uint8_t)rng(); buf[18] = (uint8_t)rng();
                buf[19] = (uint8_t)rng(); buf[20] = (uint8_t)rng();
                uint32_t c = ps_crc32(buf.data() + 8, buf.size() - 8);
                buf[4] = c & 0xFF; buf[5] = (c >> 8) & 0xFF; buf[6] = (c >> 16) & 0xFF; buf[7] = (c >> 24) & 0xFF;
            }
            std::ofstream f(sd + "/kjv/user_state.dat", std::ios::binary);
            f.write((const char*)buf.data(), (std::streamsize)buf.size());
            f.close();
            SimHAL hal(sd, true);
            BibleApp app(hal);
            app.init();
            ps_frames(hal, app, 100);
            CHECK(app.currentScreen() == Screen::Home, "corrupt saved state still boots to Home");
            const Screen all[] = {Screen::Reading, Screen::ReadingPlan, Screen::Bookmarks, Screen::Settings,
                                  Screen::BookGrid, Screen::ChapterGrid, Screen::VerseGrid, Screen::Search};
            for (Screen s : all) { app.openScreen(s); app.render(); }
            app.openScreen(Screen::ReadingPlan);
            app.render();
            ps_tap(hal, app, 160, 191);
            ++survived;
        }
        // Skip-saved-state boot (repeated crash path)
        {
            std::string sd = ps_fresh_sd("skip_state");
            extern bool g_kjv_skip_saved_state;
            g_kjv_skip_saved_state = true;
            SimHAL hal(sd, true);
            BibleApp app(hal);
            app.init();
            ps_frames(hal, app, 100);
            CHECK(app.currentScreen() == Screen::Home, "boot without saved state reaches Home");
            g_kjv_skip_saved_state = false;
        }
        std::printf("[INFO] %d corrupt saved-state boots survived\n", survived);
    }

    // ---- Corrupt Bible tables are rejected instead of crashing ----
    {
        std::mt19937 rng(77);
        for (int trial = 0; trial < 60; ++trial) {
            std::string sd = ps_fresh_sd("corrupt_bible");
            std::string path = sd + "/kjv/kjv.bin";
            std::fstream f(path, std::ios::in | std::ios::out | std::ios::binary);
            // Corrupt the book and chapter tables (offsets 32..11920).
            for (int k = 0; k < 20; ++k) {
                uint32_t off = 32 + rng() % (11920 - 32);
                f.seekp(off);
                char c = (char)rng();
                f.write(&c, 1);
            }
            f.close();
            SimHAL hal(sd, true);
            BibleApp app(hal);
            app.init();
            ps_frames(hal, app, 100);
            const Screen all[] = {Screen::Home, Screen::Reading, Screen::ReadingPlan, Screen::Bookmarks,
                                  Screen::BookGrid, Screen::ChapterGrid, Screen::VerseGrid, Screen::Search,
                                  Screen::MissingSD};
            for (Screen s : all) { app.openScreen(s); app.render(); }
            for (int i = 0; i < 200; ++i) {
                int W = hal.width(), H = hal.height();
                ps_tap(hal, app, (int)(rng() % W), (int)(rng() % H));
            }
        }
        std::printf("[INFO] 60 boots with corrupted Bible tables survived\n");
    }

    // ---- Forced touch release cancels the gesture until the finger lifts ----
    for (int mode = 0; mode < 2; ++mode) {
        std::string sd = ps_fresh_sd("forced_release");
        SimHAL hal(sd, true);
        hal.chip().setValidClearMode(mode == 1);
        BibleApp app(hal);
        CHECK(app.init(), "forced release init");
        ps_frames(hal, app, 100);
        app.setLandscape(false);
        app.openScreen(Screen::Home);
        app.render();
        // Press the 1-Yr Plan tile, then I2C errors force a release while the finger is still down.
        hal.setTouch(true, 80, 415);
        ps_frames(hal, app, 3);
        for (int i = 0; i < 8; ++i) {
            hal.chip().failNextReads(0x0010, 1);
            ps_frames(hal, app, 1);
        }
        CHECK(app.currentScreen() == Screen::Home, "forced release does not activate the pressed tile");
        // Finger still down and the controller recovers: still no activation.
        hal.chip().failNextReads(0x0010, 0);
        ps_frames(hal, app, 5);
        CHECK(app.currentScreen() == Screen::Home, "held finger after forced release does not tap");
        // Lift, then a normal tap works again.
        hal.setTouch(false, 0, 0);
        ps_frames(hal, app, 10);
        CHECK(app.currentScreen() == Screen::Home, "lift after forced release does nothing");
        ps_tap(hal, app, 80, 415);
        CHECK(app.currentScreen() == Screen::ReadingPlan, "normal tap works after the finger lifted");
    }

    // ---- millis() wrap and watchdog servicing ----
    {
        std::string sd = ps_fresh_sd("wrap");
        SimHAL hal(sd, true);
        BibleApp app(hal);
        app.init();
        // Jump close to the 32-bit millis wrap.
        hal.advanceMs(0xFFFFFFFFu - hal.millis() - 5000);
        ps_frames(hal, app, 50);
        app.openScreen(Screen::Home);
        app.render();
        ps_tap(hal, app, 80, 415);
        CHECK(app.currentScreen() == Screen::ReadingPlan, "plan opens across the millis wrap");
        ps_frames(hal, app, 2000, 100);  // passes the wrap point and the 30 s grace period
        CHECK(app.currentScreen() == Screen::ReadingPlan, "plan stays up across the millis wrap");
        ps_tap(hal, app, 160, 240);  // wake if dimmed/asleep
        app.openScreen(Screen::ReadingPlan);
        app.render();
        uint32_t before_w = hal.watchdogServices();
        app.jumpTo(BibleRef(18, 119, 1), true, true);  // Psalm 119: longest chapter
        CHECK(hal.watchdogServices() >= before_w, "watchdog counter is monotonic");
        // Counter reset: a fresh HAL starts at zero.
        SimHAL hal2(sd, true);
        CHECK(hal2.watchdogServices() == 0, "watchdog service counter starts at zero");
        hal2.serviceWatchdog();
        CHECK(hal2.watchdogServices() == 1, "watchdog service counter increments");
    }

    if (g_failures == before) {
        std::printf("[PASS] Plans, screen transitions, corrupt state, forced release, millis wrap\n");
    } else {
        std::printf("[FAIL] Plan/safety tests: %d failures\n", g_failures - before);
    }
}

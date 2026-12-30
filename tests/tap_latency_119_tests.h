// 1.1.9: buttons fire on release, and a clean tap must not wait for debounce.
#pragma once

static void tapLatency119Tests(const std::string& sd_root) {
    int before = g_failures;
    auto frame = [](SimHAL& hal, BibleApp& app, uint32_t ms = 15) { hal.advanceMs(ms); app.tick(); };
    auto boot = [&](SimHAL& hal, BibleApp& app) {
        app.init();
        app.setLandscape(false);
        for (int i = 0; i < 200 && app.currentScreen() != Screen::Home; ++i) frame(hal, app);
        app.openScreen(Screen::Home);
        app.render();
    };
    auto count = [](SimHAL& hal, const char* needle) {
        int n = 0;
        for (const auto& l : hal.chip().logLines()) if (l.find(needle) != std::string::npos) ++n;
        return n;
    };

    // Clean taps through the real touch driver: short taps and longer presses.
    for (int mode = 0; mode < 2; ++mode) {
        for (int press = 0; press < 2; ++press) {
            SimHAL hal(sd_root, true);
            hal.chip().setValidClearMode(mode == 1);
            BibleApp app(hal);
            boot(hal, app);
            hal.setTouch(true, 80, 415);
            for (int i = 0; i < (press ? 60 : 5); ++i) frame(hal, app);
            CHECK(app.currentScreen() == Screen::Home, "1.1.9 tap: button does not fire on press");
            hal.chip().clearLog();
            hal.setTouch(false, 80, 415);
            uint32_t f0 = hal.flushCount();
            int polls = 0;
            bool fired_on_release = false;
            while (polls < 3) {
                frame(hal, app);
                ++polls;
                if (count(hal, "[KJV] touch up") > 0) {
                    fired_on_release = app.currentScreen() == Screen::ReadingPlan && hal.flushCount() > f0;
                    break;
                }
            }
            std::printf("    clean tap mode=%d press=%s: polls to release=%d, fired and drawn on that poll=%d\n",
                        mode, press ? "long" : "short", polls, (int)fired_on_release);
            CHECK(fired_on_release, "1.1.9 tap: clean tap fires and draws on the first poll that reads the release");
        }
    }

    // Deliver bounce directly through the UI for 3 s, on both screens.
    for (int plan = 0; plan < 2; ++plan) {
        SimHAL hal(sd_root, true);
        hal.chip().setValidClearMode(true);  // the report style seen on the real board
        BibleApp app(hal);
        boot(hal, app);
        app.user().settings.auto_dim_sec = 0;
        while (hal.millis() < 40000) frame(hal, app, 50);
        if (plan) {
            app.openScreen(Screen::ReadingPlan);
        } else {
            app.tap(160, 90);
            app.tap(160, 85);
        }
        app.render();
        const Screen start = app.currentScreen();
        const int x = 160, y = plan ? 250 : 170;
        const uint32_t w0 = hal.backlightWrites();

        app.handleTouch(true, x, y);
        for (int i = 0; i < 20; ++i) {
            hal.advanceMs(15);
            app.handleTouch(true, x, y);
        }
        app.render();
        hal.advanceMs(15);
        app.handleTouch(false, x, y);
        const Screen first = app.currentScreen();
        CHECK(first != start, "1.1.9 tap: release changes screen immediately");

        int changes = 0, black = 0;
        uint32_t f0 = hal.flushCount();
        hal.setTouch(true, (int16_t)(x + 2), (int16_t)(y - 2));
        hal.chip().clearLog();
        for (int i = 0; i < 200; ++i) {
            // Two polls per state gives the modelled controller time to deliver each change.
            hal.setTouch((i / 2) % 2 == 0, (int16_t)(x + 2), (int16_t)(y - 2));
            frame(hal, app, 8);
            if (app.currentScreen() != first) ++changes;
            const uint16_t* fb = hal.framebuffer();
            bool all_black = true;
            for (int p = 0; p < hal.width() * hal.height() && all_black; ++p) all_black = fb[p] == 0;
            if (all_black) ++black;
        }
        int ups = count(hal, "[KJV] touch up"), downs = count(hal, "[KJV] touch down");
        std::printf("    delivered bounce %s: downs=%d ups=%d extra screen changes=%d flushes after release=%u backlight writes=%u black=%d\n",
                    plan ? "1-Yr Plan" : "Select Book", downs, ups, changes, (unsigned)(hal.flushCount() - f0),
                    (unsigned)(hal.backlightWrites() - w0), black);
        CHECK(downs >= 10 && ups >= 10, "1.1.9 tap: bounce test actually delivers repeated contacts");
        CHECK(changes == 0, "1.1.9 tap: bounce after release does not navigate again");
        CHECK(hal.flushCount() - f0 <= 1, "1.1.9 tap: bounce after release does not redraw repeatedly");
        CHECK(hal.backlightWrites() == w0 && !hal.backlightIsOff(), "1.1.9 tap: bounce keeps backlight unchanged");
        CHECK(black == 0, "1.1.9 tap: bounce causes no black frame");

        // After a stable lift, the next tap works immediately.
        hal.setTouch(false, (int16_t)x, (int16_t)y);
        for (int i = 0; i < 15; ++i) frame(hal, app);
        app.openScreen(Screen::Home);
        app.render();
        hal.setTouch(true, 80, 415);
        for (int i = 0; i < 3; ++i) frame(hal, app);
        hal.setTouch(false, 80, 415);
        for (int i = 0; i < 2; ++i) frame(hal, app);
        CHECK(app.currentScreen() == Screen::ReadingPlan, "1.1.9 tap: next tap after stable lift works immediately");
    }
    // Touch-up to action. Measure from the poll that reads the release, as the
    // touch-up log does, and also report the time since the physical lift.
    // The modelled controller queues one older pressed report, which delays
    // when the driver first sees a physical lift.
    for (int mode = 0; mode < 2; ++mode) {
        for (int phase = 0; phase < 4; ++phase) {
            SimHAL hal(sd_root, true);
            hal.chip().setValidClearMode(mode == 1);
            BibleApp app(hal);
            boot(hal, app);
            hal.setTouch(true, 80, 415);
            for (int i = 0; i < 5; ++i) frame(hal, app, 12);
            hal.advanceMs((uint32_t)phase * 3);
            const uint32_t lifted = hal.millis();
            hal.setTouch(false, 80, 415);
            uint32_t detected = 0, polled = 0;
            bool saw_up = false;
            hal.chip().clearLog();
            uint32_t f0 = hal.flushCount();
            for (int i = 0; i < 20 && app.currentScreen() == Screen::Home; ++i) {
                hal.advanceMs(12);
                polled = hal.millis();
                app.tick();
                if (!saw_up && count(hal, "[KJV] touch up") > 0) {
                    saw_up = true;
                    detected = polled;
                    break;
                }
            }
            const uint32_t latency = hal.millis() - detected;
            std::printf("    touch-up to action mode=%d phase=%d: %u ms from detected release, %u ms from physical lift\n",
                        mode, phase, (unsigned)latency, (unsigned)(hal.millis() - lifted));
            CHECK(saw_up && app.currentScreen() == Screen::ReadingPlan && hal.flushCount() > f0 && latency <= 30,
                  "1.1.9 tap: touch-up to action is <= 30 ms");
        }
    }

    // Two deliberate taps on the same button, 70-90 ms apart between release and next press.
    for (int mode = 0; mode < 2; ++mode) {
        const int gaps[] = {70, 80, 90};
        for (int g = 0; g < 3; ++g) {
            SimHAL hal(sd_root, true);
            hal.chip().setValidClearMode(mode == 1);
            BibleApp app(hal);
            boot(hal, app);
            app.openScreen(Screen::Settings);
            app.render();
            const bool initial = app.user().settings.red_letter;

            // Continuous loop timing, as on the device: tick, then wait 12 ms.
            uint32_t next_poll = hal.millis() + 12;
            auto segment = [&](bool down, int target) {
                hal.setTouch(down, 100, 218);
                const uint32_t t0 = hal.millis();
                while (hal.millis() - t0 < (uint32_t)target) {
                    if ((int32_t)(hal.millis() - next_poll) >= 0) {
                        app.tick();
                        next_poll = hal.millis() + 12;
                    } else {
                        hal.advanceMs(1);
                    }
                }
            };
            int down_ms = g == 0 ? 60 : (g == 1 ? 70 : 80);
            segment(true, down_ms);
            segment(false, gaps[g]);
            const bool after_first = app.user().settings.red_letter;
            segment(true, down_ms);
            segment(false, 100);
            const bool after_second = app.user().settings.red_letter;
            std::printf("    double tap mode=%d down=%d ms gap=%d ms: red letter %d -> %d -> %d\n",
                        mode, down_ms, gaps[g], (int)initial, (int)after_first, (int)after_second);
            CHECK(after_first != initial, "1.1.9 double tap: first tap fires");
            CHECK(after_second == initial, "1.1.9 double tap: second tap on the same button fires");
        }
    }

    std::printf("[%s] 1.1.9: clean taps fire immediately; bounces after release are ignored\n", g_failures == before ? "PASS" : "FAIL");
}

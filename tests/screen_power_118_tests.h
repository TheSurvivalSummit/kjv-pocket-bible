
// 1.1.8: screen power (backlight) ownership. Reproduces a sequence observed on hardware
// Home -> Select Book -> New Test. tab, then a finger held still for 15 s, then
// idle dim and sleep timelines. Every backlight / flush change is recorded and
// the test fails on any on/off oscillation.
#pragma once

struct PowerLog118 {
    int changes = 0;
    int off_events = 0;
    int on_events = 0;
    int last = -1;          // 0 = lit, 1 = off
    uint32_t flushes = 0;
    std::vector<std::string> lines;
    void sample(SimHAL& hal, const char* phase) {
        int off = hal.backlightIsOff() ? 1 : 0;
        if (last != -1 && off != last) {
            ++changes;
            if (off) ++off_events; else ++on_events;
            char b[120];
            std::snprintf(b, sizeof(b), "%u ms %s: backlight %s (brightness %u)", (unsigned)hal.millis(), phase,
                          off ? "OFF" : "ON", (unsigned)hal.getBrightness());
            lines.push_back(b);
        }
        last = off;
        flushes = hal.flushCount();
    }
};

static void screenPower118Tests(const std::string& sd_root) {
    int before = g_failures;
    auto frame = [](SimHAL& hal, BibleApp& app, PowerLog118& log, const char* phase, uint32_t ms = 15) {
        hal.advanceMs(ms);
        app.tick();
        log.sample(hal, phase);
    };
    auto touch = [&](SimHAL& hal, BibleApp& app, PowerLog118& log, bool down, int x, int y, const char* phase) {
        hal.setTouch(down, (int16_t)x, (int16_t)y);
        for (int i = 0; i < 12; ++i) frame(hal, app, log, phase);
    };

    // ---- 1. Navigation, held finger, idle dim/sleep, wake ----
    {
        SimHAL hal(sd_root, true);
        BibleApp app(hal);
        PowerLog118 log;
        CHECK(app.init(), "1.1.8 power: app init");
        app.setLandscape(false);
        log.sample(hal, "boot");
        for (int i = 0; i < 200 && app.currentScreen() != Screen::Home; ++i) frame(hal, app, log, "boot");
        CHECK(app.currentScreen() == Screen::Home, "1.1.8 power: reaches Home");
        CHECK(!hal.backlightIsOff(), "1.1.8 power: backlight on at Home");

        touch(hal, app, log, true, 160, 90, "goto");
        touch(hal, app, log, false, 160, 90, "goto");
        CHECK(app.currentScreen() == Screen::BookGrid, "1.1.8 power: Go To Verse opens Select Book");
        touch(hal, app, log, true, 160, 85, "nt");
        touch(hal, app, log, false, 160, 85, "nt");
        CHECK(app.currentScreen() == Screen::BookGrid, "1.1.8 power: New Test. tab stays on Select Book");

        // Finger held still for 15 s, in both touch report styles.
        uint32_t fl_before = hal.flushCount();
        hal.setTouch(true, 160, 85);
        for (int i = 0; i < 15000 / 15; ++i) frame(hal, app, log, "hold");
        uint32_t fl_hold = hal.flushCount() - fl_before;
        CHECK(fl_hold <= 2, "1.1.8 power: held finger does not cause repeated redraws");
        CHECK(log.changes == 0, "1.1.8 power: no backlight change while a finger rests on Select Book");
        CHECK(!hal.backlightIsOff() && hal.getBrightness() >= 10, "1.1.8 power: screen stays lit during held finger");
        hal.setTouch(false, 160, 85);
        const uint32_t t_physical_lift = hal.millis();
        for (int i = 0; i < 20; ++i) frame(hal, app, log, "lift");
        CHECK(app.currentScreen() == Screen::BookGrid, "1.1.8 power: resting finger release does not navigate");

        // Idle: dim at 45 s, sleep at the configured sleep time.
        uint16_t sleep_s = app.user().settings.sleep_sec ? app.user().settings.sleep_sec : 180;
        uint8_t dim_s = app.user().settings.auto_dim_sec;
        int c0 = log.changes;
        uint32_t t_lift = hal.millis();
        uint8_t bright_lift = hal.getBrightness();
        uint32_t t_dim = 0, t_sleep = 0;
        while (hal.millis() - t_lift < (uint32_t)(sleep_s + 20) * 1000u) {
            int prev = log.last;
            frame(hal, app, log, "idle", 50);
            if (log.last != prev && log.last == 0) {}
            if (!t_dim && dim_s && hal.getBrightness() < bright_lift && !hal.backlightIsOff()) t_dim = hal.millis();
            if (!t_sleep && hal.backlightIsOff()) t_sleep = hal.millis();
        }
        std::printf("    idle: dim at +%u ms, sleep(off) at +%u ms, backlight changes during idle=%d\n",
                    t_dim ? (unsigned)(t_dim - t_lift) : 0u, t_sleep ? (unsigned)(t_sleep - t_lift) : 0u, log.changes - c0);
        // Idle starts at the last touch-down sample. t_lift is recorded only after
        // 20 more lift frames, so measure the minimum from the moment the finger lifted.
        CHECK(dim_s == 0 || (t_dim && t_dim - t_physical_lift >= 30000 &&
              t_dim - t_physical_lift >= (uint32_t)dim_s * 1000u - 30u),
              "1.1.8 power: dim happens after the idle delay, not before");
        CHECK(t_sleep && t_sleep - t_lift >= (uint32_t)sleep_s * 1000u - 2000, "1.1.8 power: sleep turns the backlight off at the sleep delay");
        CHECK(log.changes - c0 == 1, "1.1.8 power: idle produces exactly one backlight change (off at sleep); dim is not an off");

        // Stay asleep 30 s: must stay off, no oscillation.
        int c1 = log.changes;
        for (int i = 0; i < 30000 / 50; ++i) frame(hal, app, log, "asleep", 50);
        CHECK(hal.backlightIsOff() && log.changes == c1, "1.1.8 power: sleeping screen stays off with no flicker");

        // Wake by touch on empty header area, then hold that finger 12 s.
        hal.setTouch(true, 300, 20);
        for (int i = 0; i < 4; ++i) frame(hal, app, log, "wake");
        CHECK(!hal.backlightIsOff(), "1.1.8 power: touch wakes the sleeping screen");
        int c2 = log.changes;
        for (int i = 0; i < 12000 / 15; ++i) frame(hal, app, log, "wake-hold");
        CHECK(!hal.backlightIsOff() && log.changes == c2, "1.1.8 power: finger held after wake keeps the screen lit");
        hal.setTouch(false, 300, 20);
        for (int i = 0; i < 10; ++i) frame(hal, app, log, "wake-lift");

        std::printf("    backlight transitions recorded: %d (off=%d, on=%d)\n", log.changes, log.off_events, log.on_events);
        for (const auto& l : log.lines) std::printf("      %s\n", l.c_str());
        CHECK(log.off_events == 1 && log.on_events == 1, "1.1.8 power: exactly one sleep-off and one wake-on in the whole sequence");
    }

    // ---- 2. Held finger while the screen is dimmed, and Freenove-style reports ----
    {
        SimHAL hal(sd_root, true);
        hal.chip().setValidClearMode(true);
        BibleApp app(hal);
        PowerLog118 log;
        app.init();
        app.setLandscape(false);
        for (int i = 0; i < 200 && app.currentScreen() != Screen::Home; ++i) frame(hal, app, log, "boot");
        touch(hal, app, log, true, 160, 90, "goto");
        touch(hal, app, log, false, 160, 90, "goto");
        touch(hal, app, log, true, 160, 85, "nt");
        touch(hal, app, log, false, 160, 85, "nt");
        // Wait until dimmed.
        uint8_t bright = hal.getBrightness();
        for (int i = 0; i < 4000 && hal.getBrightness() == bright; ++i) frame(hal, app, log, "idle", 20);
        CHECK(hal.getBrightness() < bright, "1.1.8 power: dimmed before held touch");
        int c0 = log.changes;
        hal.setTouch(true, 200, 250);
        for (int i = 0; i < 15000 / 15; ++i) frame(hal, app, log, "dim-hold");
        CHECK(hal.getBrightness() == bright && !hal.backlightIsOff(), "1.1.8 power: held finger wakes dim and stays lit");
        // Keep holding past the sleep delay: a resting finger counts as activity only at wake;
        // whatever happens, the backlight must not toggle repeatedly.
        for (int i = 0; i < 200000 / 50; ++i) frame(hal, app, log, "long-hold", 50);
        std::printf("    dim-hold: changes after wake=%d, final brightness=%u off=%d\n", log.changes - c0,
                    (unsigned)hal.getBrightness(), hal.backlightIsOff());
        CHECK(log.changes - c0 <= 3, "1.1.8 power: held finger after dim does not oscillate the backlight");
        hal.setTouch(false, 200, 250);
    }

    std::printf("[%s] 1.1.8: screen power ownership, held finger on Select Book, dim/sleep timeline\n",
                g_failures == before ? "PASS" : "FAIL");
}

// 1.1.9: a finger resting on the screen must not flicker the backlight.
// SimHAL::pollTouch advances the clock by 4 ms, like the I2C read on the board,
// so a touch stamp written mid-tick is later than the `now` sampled at tick start.
#pragma once

static void hold119Tests(const std::string& sd_root) {
    int before = g_failures;
    auto frame = [](SimHAL& hal, BibleApp& app, uint32_t ms = 15) {
        hal.advanceMs(ms);
        app.tick();
    };
    auto tap = [&](SimHAL& hal, BibleApp& app, int x, int y) {
        hal.setTouch(true, (int16_t)x, (int16_t)y);
        for (int i = 0; i < 6; ++i) frame(hal, app);
        hal.setTouch(false, (int16_t)x, (int16_t)y);
        for (int i = 0; i < 14; ++i) frame(hal, app);
    };
    auto allBlack = [](SimHAL& hal) {
        const uint16_t* fb = hal.framebuffer();
        size_t n = (size_t)hal.width() * (size_t)hal.height();
        for (size_t i = 0; i < n; ++i) if (fb[i] != 0) return false;
        return true;
    };

    struct Case { const char* name; bool plan; };
    for (Case c : {Case{"Select Book (New Test.)", false}, Case{"1-Yr Plan", true}}) {
        for (int mode = 0; mode < 2; ++mode) {  // 0 = steady hold, 1 = bouncing hold
            SimHAL hal(sd_root, true);
            BibleApp app(hal);
            char label[160];
            std::snprintf(label, sizeof(label), "1.1.9 hold: %s %s: app init", c.name, mode ? "bounce" : "steady");
            CHECK(app.init(), label);
            app.setLandscape(false);
            for (int i = 0; i < 200 && app.currentScreen() != Screen::Home; ++i) frame(hal, app);
            int hx = 160, hy = 300;
            if (!c.plan) {
                tap(hal, app, 160, 90);   // Go To Verse -> Select Book
                tap(hal, app, 160, 85);   // New Test. tab
                std::snprintf(label, sizeof(label), "1.1.9 hold: %s reached Select Book", c.name);
                CHECK(app.currentScreen() == Screen::BookGrid, label);
            } else {
                tap(hal, app, 80, 415);   // 1-Yr Plan tile
                std::snprintf(label, sizeof(label), "1.1.9 hold: %s reached the plan", c.name);
                CHECK(app.currentScreen() == Screen::ReadingPlan, label);
                hy = 250;
            }
            // Keep auto-dim from dimming during the idle wait, so the first touch is not a legitimate dim wake.
            app.user().settings.auto_dim_sec = 0;
            // Past the 30 s boot grace, so idle dim/sleep logic is live.
            while (hal.millis() < 40000) frame(hal, app, 50);
            CHECK(hal.millis() > 35000, "1.1.9 hold: clock is past 35 s before the hold");
            CHECK(!hal.backlightIsOff(), "1.1.9 hold: backlight on before the hold");

            uint32_t w0 = hal.backlightWrites(), o0 = hal.backlightOffs(), f0 = hal.flushCount();
            int end_trans = 0, black = 0, last = hal.backlightIsOff() ? 1 : 0;
            Screen s0 = app.currentScreen();
            // Steady: 150 ticks (~2.8 s). Bounce: 200 ticks alternating down/up every
            // frame (~16 ms), i.e. contact bouncing at about 30 Hz, for 3 s.
            int ticks = mode ? 200 : 150;
            hal.setTouch(true, (int16_t)hx, (int16_t)hy);
            for (int i = 0; i < ticks; ++i) {
                if (mode) hal.setTouch((i % 2) == 0, (int16_t)hx, (int16_t)hy);
                frame(hal, app, mode ? 15 : 16);
                int cur = hal.backlightIsOff() ? 1 : 0;
                if (cur != last) ++end_trans;
                last = cur;
                if (allBlack(hal)) ++black;
            }
            uint32_t writes = hal.backlightWrites() - w0, offs = hal.backlightOffs() - o0;
            std::printf("    %s %s: ticks=%d t=%u backlight writes=%u sleep-offs=%u end-of-tick transitions=%d black frames=%d flushes=%u off=%d\n",
                        c.name, mode ? "bounce" : "steady", ticks, (unsigned)hal.millis(), (unsigned)writes, (unsigned)offs,
                        end_trans, black, (unsigned)(hal.flushCount() - f0), (int)hal.backlightIsOff());
            std::snprintf(label, sizeof(label), "1.1.9 hold: %s %s: backlight never off", c.name, mode ? "bounce" : "steady");
            CHECK(!hal.backlightIsOff(), label);
            std::snprintf(label, sizeof(label), "1.1.9 hold: %s %s: 0 sleep-offs", c.name, mode ? "bounce" : "steady");
            CHECK(offs == 0, label);
            std::snprintf(label, sizeof(label), "1.1.9 hold: %s %s: 0 backlight transitions", c.name, mode ? "bounce" : "steady");
            CHECK(writes == 0 && end_trans == 0, label);
            std::snprintf(label, sizeof(label), "1.1.9 hold: %s %s: no full-screen black fill", c.name, mode ? "bounce" : "steady");
            CHECK(black == 0, label);
            std::snprintf(label, sizeof(label), "1.1.9 hold: %s %s: no repeated full redraws", c.name, mode ? "bounce" : "steady");
            CHECK(hal.flushCount() - f0 <= 2, label);
            std::snprintf(label, sizeof(label), "1.1.9 hold: %s %s: stays on the same screen", c.name, mode ? "bounce" : "steady");
            CHECK(app.currentScreen() == s0, label);
            hal.setTouch(false, (int16_t)hx, (int16_t)hy);
            for (int i = 0; i < 14; ++i) frame(hal, app);
        }
    }
    std::printf("[%s] 1.1.9: held and bouncing finger does not flicker the backlight\n", g_failures == before ? "PASS" : "FAIL");
}

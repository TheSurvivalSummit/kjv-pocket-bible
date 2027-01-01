#pragma once
// Tests for 1.1.10 Power Off flow: confirm, cancel, state save, deep sleep, and resume.
static void powerOff1110Tests(const std::string& sd_root) {
    namespace fs = std::filesystem;
    const std::string dir = g_test_tmp + "/kjv_power_off_1110";
    fs::remove_all(dir);
    fs::create_directories(dir + "/kjv");
    for (const char* n : {"kjv.bin", "kjv.idx"}) {
        fs::copy_file(fs::path(sd_root) / "kjv" / n, fs::path(dir) / "kjv" / n,
                      fs::copy_options::overwrite_existing);
    }

    // 1. Cancel from Home header Power Off (Portrait and Landscape)
    for (int land = 0; land < 2; ++land) {
        SimHAL hal(dir, true);
        BibleApp app(hal);
        CHECK(app.init(), "1.1.10 power off: init");
        hal.advanceMs(1500);
        app.tick();
        app.setLandscape(land != 0);
        app.render();

        const int W = hal.width(), H = hal.height();
        // Tap Home header Off button (W - 72, 4, 66, 44)
        app.tap(W - 39, 26);
        CHECK(app.currentScreen() == Screen::PowerOffConfirm, "1.1.10 power off: Home header opens confirm");
        CHECK(!hal.deepSlept(), "1.1.10 power off: confirm screen does not sleep");

        // Save preview screenshots in portrait and landscape
        if (land == 0) {
            hal.savePNG(g_project_root + "/screenshots/1110_power_off_confirm_portrait.png");
        } else {
            hal.savePNG(g_project_root + "/screenshots/1110_power_off_confirm_landscape.png");
        }

        // Tap Cancel button (left half below card)
        const int by = (W > H) ? (68 + 150 + 18 + 29) : (96 + 196 + 32 + 32);
        app.tap(16 + 40, by);
        CHECK(app.currentScreen() == Screen::Home, "1.1.10 power off: Cancel from Home returns to Home");
        CHECK(!hal.deepSlept() && !hal.backlightIsOff(), "1.1.10 power off: Cancel keeps device awake");

        // Open again and tap Top-Bar Back
        app.tap(W - 39, 26);
        CHECK(app.currentScreen() == Screen::PowerOffConfirm, "1.1.10 power off: reopen confirm");
        app.tap(30, 27);
        CHECK(app.currentScreen() == Screen::Home, "1.1.10 power off: Back returns to Home");
    }

    // 2. Settings -> Power Options -> Power Off -> Cancel returns to Settings (both orientations)
    for (int land = 0; land < 2; ++land) {
        SimHAL hal(dir, true);
        BibleApp app(hal);
        CHECK(app.init(), "1.1.10 power off settings: init");
        hal.advanceMs(1500);
        app.tick();
        app.setLandscape(land != 0);
        app.openScreen(Screen::Settings);
        app.render();

        const int W = hal.width(), H = hal.height();
        // Tap "Power Options" button (bottom right)
        app.tap(W - 60, H - 32);
        app.render();
        if (land == 0) {
            hal.savePNG(g_project_root + "/screenshots/1110_settings_power_portrait.png");
        } else {
            hal.savePNG(g_project_root + "/screenshots/1110_settings_power_landscape.png");
        }

        // Tap Power Off row (3rd row on page 1)
        const int pwr_y = (H < 360) ? (62 + 52 * 2 + 23) : (62 + 64 * 2 + 28);
        app.tap(W / 2, pwr_y);
        CHECK(app.currentScreen() == Screen::PowerOffConfirm, "1.1.10 power off: Settings row opens confirm");

        // Cancel returns to Settings
        const int by = (W > H) ? (68 + 150 + 18 + 29) : (96 + 196 + 32 + 32);
        app.tap(16 + 40, by);
        CHECK(app.currentScreen() == Screen::Settings, "1.1.10 power off: Cancel from Settings returns to Settings");
        CHECK(!hal.deepSlept(), "1.1.10 power off: Settings cancel does not sleep");
    }

    // 3. Reading state save, Confirm Power Off, 2 s message, Deep Sleep, and Resume after RESET
    BibleRef expected_pos{};
    {
        SimHAL hal(dir, true);
        BibleApp app(hal);
        CHECK(app.init(), "1.1.10 power off confirm: init");
        hal.advanceMs(1500);
        app.tick();
        app.setLandscape(false);
        app.render();
        hal.savePNG(g_project_root + "/screenshots/1110_home_portrait.png");

        // Jump to John 3:1 (book 42, ch 3, v 1) and swipe to next page so verse advances in RAM
        app.jumpTo({42, 3, 1}, false, true);
        const uint8_t v_before = app.user().last_pos.verse;
        app.swipe(260, 240, 60, 240); // nextPage() updates last_pos.verse without saving yet
        expected_pos = app.user().last_pos;
        CHECK(expected_pos.book == 42 && expected_pos.chapter == 3 && expected_pos.verse > v_before,
              "1.1.10 power off: page turn advanced reading verse in RAM");

        // Go Home and open Power Off confirm
        app.openScreen(Screen::Home);
        app.render();
        const uint32_t saves_before = hal.saveCount();
        const int W = hal.width(), H = hal.height();
        app.tap(W - 39, 26);
        CHECK(app.currentScreen() == Screen::PowerOffConfirm, "1.1.10 power off: opened confirm after reading");

        // Tap Confirm ("Power Off", right button)
        const int by = (W > H) ? (68 + 150 + 18 + 29) : (96 + 196 + 32 + 32);
        app.tap(W - 16 - 40, by);
        CHECK(app.currentScreen() == Screen::PowerOffMessage, "1.1.10 power off: shows off message screen");
        CHECK(app.isPowerOffPending(), "1.1.10 power off: pending timer active");
        CHECK(hal.saveCount() > saves_before, "1.1.10 power off: saved user state before sleeping");
        CHECK(!hal.deepSlept(), "1.1.10 power off: waits 2 s before deep sleep");
        hal.savePNG(g_project_root + "/screenshots/1110_power_off_message.png");

        // Stray touch during the 2 s message must be ignored
        app.tap(160, 240);
        CHECK(app.currentScreen() == Screen::PowerOffMessage && app.isPowerOffPending(),
              "1.1.10 power off: stray touch ignored while shutting down");

        // Halfway through 2 s wait: still showing message
        hal.advanceMs(1000);
        app.tick();
        CHECK(!hal.deepSlept() && app.isPowerOffPending(), "1.1.10 power off: still waiting at 1 s");

        // After 2 s total: enters deep sleep with backlight off
        hal.advanceMs(1100);
        app.tick();
        CHECK(hal.deepSlept() && hal.deepSleepCount() == 1, "1.1.10 power off: entered deep sleep after 2 s");
        CHECK(hal.backlightIsOff(), "1.1.10 power off: backlight turned off in deep sleep");
        CHECK(!app.isPowerOffPending(), "1.1.10 power off: pending cleared after deep sleep");
    }

    // 4. Simulated RESET reboot: reading position resumes right where user left off
    {
        SimHAL hal2(dir, true);
        BibleApp app2(hal2);
        CHECK(app2.init(), "1.1.10 power off resume: fresh boot init");
        CHECK(app2.user().last_pos.book == expected_pos.book &&
              app2.user().last_pos.chapter == expected_pos.chapter &&
              app2.user().last_pos.verse == expected_pos.verse,
              "1.1.10 power off resume: reading position restored after RESET");
    }

    fs::remove_all(dir);
    std::printf("[PASS] 1.1.10 Power Off: Home & Settings entry, Cancel, state save, 2 s message, deep sleep, resume\n");
}

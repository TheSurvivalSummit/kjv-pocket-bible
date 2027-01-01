// Hardware-model touch tests: the simulator runs the real touch driver
// (src/platform/touch_driver.cpp) against a model of the ST77922 TDDI touch chip.
#include "../src/platform/hal_sim.h"
#include "../src/ui/app.h"
#include <cstdio>
#include <string>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unistd.h>
#include <fcntl.h>

struct StdoutCapture {
    int saved = -1;
    std::string path;
    void start() { extern std::string g_test_tmp; path = g_test_tmp + "/touch_stdout.txt"; std::fflush(stdout); saved = dup(1); int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644); dup2(fd, 1); close(fd); }
    std::string stop() { std::fflush(stdout); dup2(saved, 1); close(saved); std::ifstream f(path); return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); }
};

static void frame(SimHAL& hal, BibleApp& app, uint32_t ms = 20) {
    hal.advanceMs(ms);
    app.tick();
}

static void reachHome(SimHAL& hal, BibleApp& app) {
    for (int i = 0; i < 100 && app.currentScreen() != Screen::Home; ++i) frame(hal, app, 20);
}

static void touchHardwareTests(const std::string& sd_root) {
    int before = g_failures;

    // ---- Boot order and detection ----
    {
        SimHAL hal(sd_root, true);
        const auto& order = hal.bootOrder();
        CHECK(order.size() == 5 && order[0] == BootStep::DisplayBuffers && order[1] == BootStep::Display &&
              order[2] == BootStep::MountSD && order[3] == BootStep::DisplayStrip && order[4] == BootStep::Touch,
              "boot order is display buffers, display, SD, full display strip, then touch");
        CHECK(hal.touchDriver().kind() == TouchKind::ST77922, "ST77922 detected after display Sleep Out");
        CHECK(hal.chip().logContains("[KJV] touch controller: ST77922 addr=0x55"), "serial log: touch controller ST77922 addr=0x55");
        CHECK(hal.chip().logContains("max points=5"), "serial log: max points=5");
    }

    // ---- Tap Go To Verse through the modelled chip ----
    {
        SimHAL hal(sd_root, true);
        BibleApp app(hal);
        CHECK(app.init(), "touch test app init");
        app.setLandscape(false);
        reachHome(hal, app);
        CHECK(app.currentScreen() == Screen::Home, "starts on Home");
        hal.chip().clearLog();
        StdoutCapture cap; cap.start();

        hal.setTouch(true, 160, 92);  // centre of the Go To Verse button (y 62..122)
        for (int i = 0; i < 5; ++i) frame(hal, app);
        CHECK(hal.chip().logContains("[KJV] touch down ST77922 (160,92)"), "Go To Verse: touch down logged at (160,92)");
        CHECK(app.currentScreen() == Screen::Home, "Go To Verse: still Home while finger is down");
        CHECK(hal.chip().lastPointReadLen() == 35, "driver reads all 5 points (35 bytes) per report");

        hal.setTouch(false, 160, 92);
        for (int i = 0; i < 10; ++i) frame(hal, app);
        std::string captured = cap.stop();
        CHECK(hal.chip().logContains("[KJV] touch up"), "Go To Verse: touch up logged after release");
        CHECK(app.currentScreen() == Screen::BookGrid, "Go To Verse: release opens BookGrid");
        CHECK(captured.find("[KJV] screen -> BookGrid") != std::string::npos, "Go To Verse: screen -> BookGrid logged");
        CHECK(hal.chip().shortReads() == 0, "no short point reads");
        CHECK(!hal.chip().withCoord(), "report latch cleared after full reads");

        // Log order: down before up before screen change
        std::string lg = captured;
        size_t d = lg.find("touch down"), u = lg.find("touch up"), s = lg.find("screen -> BookGrid");
        CHECK(d != std::string::npos && u != std::string::npos && s != std::string::npos && d < u && u < s,
              "order is touch down, touch up, screen -> BookGrid");
    }

    // ---- Second button, using the real raw bytes from a hardware diagnostic ----
    // Photo: "ST77922 0x55 up x=81 y=314", raw info=08 pt=00 51 01 3A 06 00 00
    {
        const uint8_t raw_pt[7] = {0x00, 0x51, 0x01, 0x3A, 0x06, 0x00, 0x00};
        int rx = ((raw_pt[0] & 0x3F) << 8) | raw_pt[1];
        int ry = ((raw_pt[2] & 0x3F) << 8) | raw_pt[3];
        CHECK(rx == 81 && ry == 314, "real raw bytes decode to x=81 y=314");
        CHECK((raw_pt[0] & 0x80) == 0, "real raw bytes are the release report (Valid bit clear)");

        SimHAL hal(sd_root, true);
        BibleApp app(hal);
        CHECK(app.init(), "second button app init");
        app.setLandscape(false);
        reachHome(hal, app);
        hal.chip().clearLog();
        hal.setTouch(true, (int16_t)rx, (int16_t)ry);  // Search tile, top-left of the 2x2 grid
        for (int i = 0; i < 4; ++i) frame(hal, app);
        CHECK(hal.chip().logContains("[KJV] touch down ST77922 (81,314)"), "Search: touch down at (81,314)");
        hal.setTouch(false, (int16_t)rx, (int16_t)ry);
        for (int i = 0; i < 10; ++i) frame(hal, app);
        // After release the chip holds exactly the photographed bytes.
        uint8_t pt[7] = {0};
        hal.chip().readReg16(0x55, 0x0014, pt, 7);
        bool same = true;
        for (int i = 0; i < 7; ++i) same = same && pt[i] == raw_pt[i];
        CHECK(same, "model reproduces the photographed raw bytes after release");
        CHECK(hal.chip().logContains("[KJV] touch up"), "Search: touch up logged");
CHECK(app.currentScreen() == Screen::Search, "Search: release opens Search");
    }

    // ---- Wake from dim ----
    {
        SimHAL hal(sd_root, true);
        BibleApp app(hal);
        CHECK(app.init(), "dim test app init");
        app.setLandscape(false);
        reachHome(hal, app);
        uint8_t bright = hal.getBrightness();
        for (int i = 0; i < 60 * 50 && hal.getBrightness() == bright; ++i) frame(hal, app, 20);
        CHECK(hal.millis() >= 30000 && hal.getBrightness() < bright, "screen dimmed after idle");
        uint8_t dimmed = hal.getBrightness();
        hal.chip().clearLog();
        hal.setTouch(true, 120, 20);  // header title area, not a navigation button
        frame(hal, app);
        CHECK(hal.getBrightness() > dimmed, "touch wakes the dimmed screen");
        CHECK(hal.chip().logContains("[KJV] touch down"), "wake: touch down logged");
        hal.setTouch(false, 120, 20);
        for (int i = 0; i < 10; ++i) frame(hal, app);
        CHECK(hal.chip().logContains("[KJV] touch up"), "wake: touch up logged");
        for (int i = 0; i < 5; ++i) frame(hal, app);
        // Next tap must still navigate (release was seen, so touch_was_down_ is clear).
        hal.setTouch(true, 160, 92);
        for (int i = 0; i < 10; ++i) frame(hal, app);
        hal.setTouch(false, 160, 92);
        for (int i = 0; i < 10; ++i) frame(hal, app);
        CHECK(app.currentScreen() == Screen::BookGrid, "after wake, Go To Verse still navigates");
    }

    // ---- Regression: v1.1.1 boot order (touch probed before display) ----
    {
        SimHAL hal(sd_root, true);
        hal.rebootWithTouchBeforeDisplay();
        CHECK(hal.touchDriver().kind() == TouchKind::NONE, "v1.1.1 order: touch not detected at boot");
        BibleApp app(hal);
        CHECK(app.init(), "regression app init");
        app.setLandscape(false);
        reachHome(hal, app);
        hal.setTouch(true, 160, 92);
        for (int i = 0; i < 5; ++i) frame(hal, app);
        // The once-per-second retry finds the controller now that the display is up.
        hal.setTouch(false, 160, 92);
        for (int i = 0; i < 60; ++i) frame(hal, app);
        CHECK(hal.touchDriver().kind() == TouchKind::ST77922, "retry detects ST77922 within about a second");
        hal.setTouch(true, 160, 92);
        for (int i = 0; i < 10; ++i) frame(hal, app);
        hal.setTouch(false, 160, 92);
        for (int i = 0; i < 10; ++i) frame(hal, app);
        CHECK(app.currentScreen() == Screen::BookGrid, "after retry, taps navigate");
    }

    // ---- Latched report: a short read would keep the old report ----
    {
        SimHAL hal(sd_root, true);
        hal.chip().fingerDown(160, 92);
        uint8_t info = 0, pt[7];
        hal.chip().readReg16(0x55, 0x0010, &info, 1);
        hal.chip().readReg16(0x55, 0x0014, pt, 7);  // v1.1.1 read length
        CHECK((info & 0x08) && (pt[0] & 0x80), "chip reports the press");
        hal.chip().fingerUp();
        hal.chip().readReg16(0x55, 0x0010, &info, 1);
        hal.chip().readReg16(0x55, 0x0014, pt, 7);
        CHECK((info & 0x08) && (pt[0] & 0x80), "short read leaves the press latched after release (v1.1.1 bug 2)");
        uint8_t full[35];
        hal.chip().readReg16(0x55, 0x0014, full, 35);
        hal.chip().readReg16(0x55, 0x0010, &info, 1);
        CHECK(info & 0x08, "after the full read the release report is delivered");
        hal.chip().readReg16(0x55, 0x0014, full, 35);
        CHECK((full[0] & 0x80) == 0, "release report has Valid clear");
    }

    // ---- Freenove-style held presses: Valid bit clear ----
    {
        // A photographed report from a real board, loaded byte for byte into the register model.
        const uint8_t hw_report[7] = {0x00, 0x51, 0x01, 0x3A, 0x06, 0x00, 0x00};
        const uint8_t hw_report2[7] = {0x00, 0x2F, 0x01, 0x06, 0x06, 0x00, 0x00};  // x=47, y=262
        SimHAL hal(sd_root, true);
        hal.chip().injectRawReport(0x08, hw_report);
        for (int i = 0; i < 5; ++i) {
            TouchEvent e = hal.pollTouch();
            CHECK(e.down && e.x == 81 && e.y == 314, "The hardware's exact bytes with Valid clear count as a held press at (81,314)");
        }
        CHECK(hal.chip().lastPointReadLen() == 35, "Valid-clear report: full 35 bytes read");
        hal.chip().endRawReport();
        TouchEvent up = hal.pollTouch();
        CHECK(!up.down, "exact bytes: no coordinate report reads as up");

        hal.chip().injectRawReport(0x08, hw_report2);
        TouchEvent e2 = hal.pollTouch();
        CHECK(e2.down && e2.x == 47 && e2.y == 262, "The hardware's second report counts as a press at (47,262)");
        hal.chip().endRawReport();
        CHECK(!hal.pollTouch().down, "second report released");

        hal.chip().injectRawReport(0x00, hw_report);
        CHECK(!hal.pollTouch().down, "coordinates without With Coord. are not a press");
        hal.chip().endRawReport();

        const uint8_t zero[7] = {0};
        hal.chip().injectRawReport(0x08, zero);
        // A raw report is held by the model until endRawReport().
        CHECK(!hal.pollTouch().down, "report with all-zero coordinates is not a press");
        hal.chip().endRawReport();

        const uint8_t outside[7] = {0x01, 0x40, 0x00, 0x10, 0, 0, 0};  // x=320
        hal.chip().injectRawReport(0x08, outside);
        CHECK(!hal.pollTouch().down, "fallback ignores coordinates outside the panel");
        hal.chip().endRawReport();

        // A point with Valid set takes priority over an earlier fallback point.
        uint8_t buf[35] = {0};
        std::memcpy(buf, hw_report, 7);
        buf[7] = 0x80; buf[8] = 100; buf[9] = 0; buf[10] = 120;
        St77922Point d = decodeSt77922(0x08, buf, 5, PANEL_W, PANEL_H);
        CHECK(d.pressed && d.x == 100 && d.y == 120 && d.index == 1, "Valid-set point takes priority over fallback");
        d = decodeSt77922(0x08, buf, 1, PANEL_W, PANEL_H);
        CHECK(d.pressed && d.x == 81 && d.y == 314, "shared decoder (used by diagnostic) detects fallback point");
    }

    for (int mode = 0; mode < 2; ++mode) {
        const bool clear = mode == 1;
        SimHAL hal(sd_root, true);
        hal.chip().setValidClearMode(clear);
        BibleApp app(hal);
        CHECK(app.init(), "valid mode app init");
        app.setLandscape(false);
        reachHome(hal, app);
        hal.chip().clearLog();

        // Check the report bytes by peeking through a short read, which leaves it latched.
        hal.setTouch(true, 160, 92);
        uint8_t info = 0, peek[1] = {0};
        hal.chip().readReg16(0x55, 0x0010, &info, 1);
        hal.chip().readReg16(0x55, 0x0014, peek, 1);

        StdoutCapture cap; cap.start();
        for (int i = 0; i < 5; ++i) frame(hal, app);
        CHECK((info & 0x08) != 0, "held touch sets With Coord.");
        CHECK(((peek[0] & 0x80) == 0) == clear, "held touch report has the expected Valid bit");
        CHECK(hal.chip().logContains("[KJV] touch down ST77922 (160,92)"), "Go To Verse press detected in both Valid modes");
        CHECK(!hal.chip().logContains("[KJV] touch up"), "held touch does not release early");
        CHECK(app.currentScreen() == Screen::Home, "still Home while held");

        hal.setTouch(false, 160, 92);
        // The model may already hold one unread press report, and Valid-set mode also
        // sends a release report that keeps the last coordinates.
        for (int i = 0; i < (clear ? 9 : 10); ++i) {
            frame(hal, app);
        }
        std::string captured = cap.stop();
        CHECK(hal.chip().logContains("[KJV] touch up"), "release detected in both Valid modes");
        CHECK(app.currentScreen() == Screen::BookGrid, "Go To Verse opens BookGrid in both Valid modes");
        size_t d = captured.find("touch down"), u = captured.find("touch up"), s = captured.find("screen -> BookGrid");
        CHECK(d != std::string::npos && u != std::string::npos && s != std::string::npos && d < u && u < s,
              "both Valid modes: touch down, touch up, screen -> BookGrid");
    }

    // Valid-clear tap whose release happens while a press report is still unread.
    {
        SimHAL hal(sd_root, true);
        hal.chip().setValidClearMode(true);
        BibleApp app(hal);
        CHECK(app.init(), "quick tap app init");
        app.setLandscape(false);
        reachHome(hal, app);
        hal.chip().clearLog();
        hal.setTouch(true, 81, 314);
        frame(hal, app);
        CHECK(hal.chip().logContains("[KJV] touch down ST77922 (81,314)"), "Valid-clear Search press");
        hal.setTouch(false, 81, 314);
        frame(hal, app);  // may still deliver the previously latched press
        frame(hal, app);  // released at most one poll late
        CHECK(hal.chip().logContains("[KJV] touch up"), "Valid-clear release within two polls");
        for (int i = 0; i < 8; ++i) frame(hal, app);  // release debounce (120 ms)
        CHECK(app.currentScreen() == Screen::Search, "Valid-clear Search tap opens Search");
    }

    // ---- I2C errors hold the previous touch state ----
    for (int mode = 0; mode < 2; ++mode) {
        SimHAL hal(sd_root, true);
        hal.chip().setValidClearMode(mode == 1);
        const uint16_t regs[2] = {0x0010, 0x0014};
        hal.chip().failNextReads(regs[0], 1);
        CHECK(!hal.pollTouch().down, "I2C error while up stays up");
        hal.chip().clearLog();
        hal.chip().fingerDown(160, 92);
        TouchEvent e = hal.pollTouch();
        CHECK(e.down && e.x == 160 && e.y == 92, "press before I2C errors");
        for (uint16_t reg : regs) {
            hal.chip().failNextReads(reg, 2);
            for (int i = 0; i < 2; ++i) {
                e = hal.pollTouch();
                CHECK(e.down && e.x == 160 && e.y == 92, "I2C error holds the previous pressed state and coordinates");
            }
        }
        CHECK(!hal.chip().logContains("[KJV] touch up"), "I2C error does not log a false touch up");
        hal.chip().fingerUp();
        bool released = false;
        for (int i = 0; i < 3; ++i) if (!hal.pollTouch().down) released = true;
        CHECK(released, "release is detected after I2C recovers");
    }

    // ---- Persistent I2C errors force a release; a dropped chip is re-detected ----
    for (int mode = 0; mode < 2; ++mode) {
        for (int which = 0; which < 3; ++which) {
            SimHAL hal(sd_root, true);
            hal.chip().setValidClearMode(mode == 1);
            hal.chip().fingerDown(160, 92);
            CHECK(hal.pollTouch().down, "persistent error test: initial press");
            hal.chip().clearLog();
            const uint16_t reg = which == 1 ? 0x0014 : 0x0010;
            // which == 0/1: 20 ms polls; which == 2: slow 60 ms polls.
            const uint32_t step = which == 2 ? 60 : 20;
            uint32_t elapsed = 0;
            bool saw_release = false;
            for (int i = 0; i < 20 && !saw_release; ++i) {
                if (i > 0) { hal.advanceMs(step); elapsed += step; }
                hal.chip().failNextReads(reg, 1);
                // Make sure the failing register is actually reached.
                if (reg == 0x0014 && !hal.chip().withCoord()) hal.chip().fingerDown(160, 92);
                TouchEvent e = hal.pollTouch();
                if (!e.down) {
                    saw_release = true;
                    CHECK(elapsed <= 120, "persistent I2C errors release within about 100 ms");
                } else if (i < 4 && which != 2) {
                    CHECK(e.x == 160 && e.y == 92, "brief I2C errors keep coordinates");
                }
            }
            CHECK(saw_release, "persistent errors mid-press force a release");
            CHECK(hal.chip().logContains("[KJV] touch up"), "forced release is logged");
            CHECK(hal.touchDriver().kind() == TouchKind::ST77922, "controller retained after a short series of errors");
            hal.chip().failNextReads(reg, 0);
        }

        // Release before 100 ms is not required; check the boundary at 20 ms polls.
        {
            SimHAL hal(sd_root, true);
            hal.chip().setValidClearMode(mode == 1);
            hal.chip().fingerDown(160, 92);
            CHECK(hal.pollTouch().down, "boundary test: initial press");
            for (int i = 0; i < 4; ++i) {
                hal.chip().failNextReads(0x0010, 1);
                CHECK(hal.pollTouch().down, "fewer than 5 errors hold the press");
                hal.advanceMs(20);
            }
            hal.chip().failNextReads(0x0010, 1);
            CHECK(!hal.pollTouch().down, "fifth consecutive error releases the press");
        }

        // Chip drops off the bus mid-press and comes back.
        {
            SimHAL hal(sd_root, true);
            hal.chip().setValidClearMode(mode == 1);
            BibleApp app(hal);
            CHECK(app.init(), "dropout app init");
            app.setLandscape(false);
            reachHome(hal, app);
            hal.setTouch(true, 81, 314);
            frame(hal, app);
            CHECK(hal.chip().logContains("[KJV] touch down ST77922 (81,314)"), "dropout: press before dropout");
            hal.chip().setOffline(true);
            uint32_t start = hal.millis();
            for (int i = 0; i < 30; ++i) frame(hal, app);
            CHECK(hal.touchDriver().kind() == TouchKind::ST77922, "dropout: still before 1 s, controller not yet dropped");
            for (int i = 0; i < 40; ++i) frame(hal, app);
            CHECK(hal.millis() - start >= 1000, "dropout lasted over 1 s");
            CHECK(hal.touchDriver().kind() == TouchKind::NONE, "dropout: controller marked none after 1 s of errors");
            CHECK(!hal.pollTouch().down, "dropout: touch is released");

            // Lift the finger while offline by clearing the previous physical press.
            hal.chip().fingerUp();
            hal.chip().setOffline(false);
            frame(hal, app);
            int waited = 0;
            while (hal.touchDriver().kind() == TouchKind::NONE && waited < 60) {
                frame(hal, app);
                ++waited;
            }
            CHECK(hal.touchDriver().kind() == TouchKind::ST77922, "returned chip is re-detected within about 1 s");
            for (int i = 0; i < 10; ++i) frame(hal, app);

            app.openScreen(Screen::Home);
            frame(hal, app);
            hal.chip().clearLog();
            hal.setTouch(true, 160, 92);
            for (int i = 0; i < 10; ++i) frame(hal, app);
            CHECK(hal.chip().logContains("[KJV] touch down ST77922 (160,92)"), "after re-detection: touch down");
            hal.setTouch(false, 160, 92);
            for (int i = 0; i < 10; ++i) frame(hal, app);
            CHECK(hal.chip().logContains("[KJV] touch up"), "after re-detection: touch up");
            CHECK(app.currentScreen() == Screen::BookGrid, "after re-detection: tap opens BookGrid");
        }
    }

    std::printf("[%s] Hardware-model touch: boot order, Go To Verse tap, Search tap with real raw bytes, wake from dim, retry, latched report\n",
                g_failures == before ? "PASS" : "FAIL");
}


// 1.1.8: the ST77922 TDDI drives touch and display. The firmware must never send it
// a data write (only the register-address bytes that precede a read, as Freenove does).
#pragma once

static void touchWrites118Tests(const std::string& sd_root) {
    int before = g_failures;
    auto frame = [](SimHAL& hal, BibleApp& app, uint32_t ms = 15) {
        hal.advanceMs(ms);
        app.tick();
    };

    SimHAL hal(sd_root, true);
    BibleApp app(hal);
    CHECK(app.init(), "1.1.8 touch writes: app init");
    app.setLandscape(false);
    for (int i = 0; i < 200 && app.currentScreen() != Screen::Home; ++i) frame(hal, app);
    // Home -> Select Book -> New Test.
    auto tap = [&](int x, int y) {
        hal.setTouch(true, (int16_t)x, (int16_t)y);
        for (int i = 0; i < 12; ++i) frame(hal, app);
        hal.setTouch(false, (int16_t)x, (int16_t)y);
        for (int i = 0; i < 12; ++i) frame(hal, app);
    };
    tap(160, 90);
    tap(160, 85);
    CHECK(app.currentScreen() == Screen::BookGrid, "1.1.8 touch writes: on Select Book");
    CHECK(hal.chip().writesTo55() == 0, "1.1.8 touch writes: zero data writes to 0x55 during boot detect and navigation");

    // 15 s held finger with injected I2C errors: bursts of failed reads.
    hal.setTouch(true, 160, 85);
    for (int i = 0; i < 15000 / 15; ++i) {
        if (i % 40 == 10) hal.chip().failNextReads(0x0010, 3);
        frame(hal, app);
    }
    CHECK(hal.chip().writesTo55() == 0, "1.1.8 touch writes: zero data writes during 15 s held finger with I2C errors");
    hal.setTouch(false, 160, 85);
    for (int i = 0; i < 10; ++i) frame(hal, app);

    // Controller disappears: errors persist, kind goes NONE, re-detect runs with backoff.
    hal.chip().setOffline(true);
    uint32_t t0 = hal.millis();
    uint32_t rd0 = hal.touchRedetects();
    std::vector<uint32_t> times;
    uint32_t seen = rd0;
    while (hal.millis() - t0 < 40000) {
        frame(hal, app, 20);
        uint32_t now = hal.touchRedetects();
        if (now != seen) { times.push_back(hal.millis() - t0); seen = now; }
    }
    std::printf("    re-detect times after controller loss (ms):");
    for (auto t : times) std::printf(" %u", (unsigned)t);
    std::printf("\n");
    CHECK(times.size() >= 4, "1.1.8 touch writes: re-detect keeps trying while the controller is absent");
    // Gaps between consecutive re-detects must be non-decreasing and reach 10 s, never above ~10 s.
    bool backoff_ok = times.size() >= 4;
    for (size_t i = 2; i < times.size(); ++i) {
        uint32_t g_prev = times[i - 1] - times[i - 2];
        uint32_t g = times[i] - times[i - 1];
        if (g + 60 < g_prev) backoff_ok = false;
        if (g > 10200) backoff_ok = false;
    }
    if (times.size() >= 2) {
        uint32_t last_gap = times.back() - times[times.size() - 2];
        CHECK(last_gap >= 9800 && last_gap <= 10200, "1.1.8 touch writes: re-detect backoff tops out at 10 s");
    }
    CHECK(backoff_ok, "1.1.8 touch writes: re-detect intervals back off and never exceed 10 s");
    CHECK(hal.chip().writesTo55() == 0, "1.1.8 touch writes: zero data writes to 0x55 during re-detect");
    CHECK(hal.touchI2cErrors() > 0, "1.1.8 touch writes: I2C errors are counted");

    // Controller returns: detected again, still no writes.
    hal.chip().setOffline(false);
    for (int i = 0; i < 12000 / 20; ++i) frame(hal, app, 20);
    tap(160, 85);
    CHECK(hal.chip().writesTo55() == 0, "1.1.8 touch writes: zero data writes after the controller returns");
    std::printf("    totals: writes to 0x55=%u, probes=%u, reads=%u, i2c errors=%u, re-detects=%u\n",
                (unsigned)hal.chip().writesTo55(), (unsigned)hal.chip().probesTo55(), (unsigned)hal.chip().readsTo55(),
                (unsigned)hal.touchI2cErrors(), (unsigned)hal.touchRedetects());

    std::printf("[%s] 1.1.8: no data writes to ST77922 0x55, read-only re-detect with backoff\n",
                g_failures == before ? "PASS" : "FAIL");
}

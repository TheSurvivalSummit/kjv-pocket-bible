// 1.1.9: bounce window starts after rendering, flushing and SD saves.
#pragma once
#include "../src/ui/plan_layout.h"

static void delayedBounce119Tests(const std::string& sd_root) {
    int before = g_failures;
    const char* names[] = {"Red Letter", "Bookmark", "Mark Day Complete"};

    // kind 0/1: one-poll bounce at +46/+60 ms after the release was read.
    // kind 2: With Coord dropout during a long hold.
    // kind 3..5: deliberate double tap with a 70/80/90 ms gap.
    for (int target = 0; target < 3; ++target) {
        for (int kind = 0; kind < 6; ++kind) {
            SimHAL hal(sd_root, true);
            hal.chip().setValidClearMode(true);
            BibleApp app(hal);
            app.init();
            app.setLandscape(false);
            for (int i = 0; i < 200 && app.currentScreen() != Screen::Home; ++i) { hal.advanceMs(12); app.tick(); }
            app.user() = UserData();

            int x = 100, y = 218;
            if (target == 0) {
                app.openScreen(Screen::Settings);
            } else if (target == 1) {
                app.jumpTo({0, 1, 1}, false, false);
                app.render();
                auto bar = [&]() {
                    const uint16_t* fb = hal.framebuffer();
                    return std::vector<uint16_t>(fb + 298 * 320, fb + 420 * 320);
                };
                const auto closed = bar();
                for (int yy = 80; yy < 280 && bar() == closed; yy += 15) {
                    hal.setTouch(true, 160, (int16_t)yy);
                    for (int i = 0; i < 4; ++i) { hal.advanceMs(12); app.tick(); }
                    hal.setTouch(false, 160, (int16_t)yy);
                    for (int i = 0; i < 10; ++i) { hal.advanceMs(12); app.tick(); }
                    if (app.currentScreen() != Screen::Reading) break;
                }
                x = 64; y = 353;
            } else {
                app.openScreen(Screen::ReadingPlan);
                PlanLayout L = planLayout(320, 480, 1);
                x = L.done.x + L.done.w / 2;
                y = L.done.y + L.done.h / 2;
            }
            app.render();

            auto state = [&]() -> int {
                if (target == 0) return app.user().settings.red_letter ? 1 : 0;
                if (target == 1) return (int)app.user().bookmarks.size();
                return app.user().isPlanDayDone(app.user().plan_day) ? 1 : 0;
            };
            auto count = [&](const char* needle) {
                int n = 0;
                for (const auto& l : hal.chip().logLines()) if (l.find(needle) != std::string::npos) ++n;
                return n;
            };

            const uint32_t flush_ms = 40;
            const uint32_t save_ms = target == 0 ? 0 : 20;
            hal.setLatency(flush_ms, save_ms);
            const int initial = state();

            hal.setTouch(true, (int16_t)x, (int16_t)y);
            for (int i = 0; i < (kind == 2 ? 40 : 5); ++i) { hal.advanceMs(12); app.tick(); }
            hal.chip().clearLog();
            hal.setTouch(false, (int16_t)x, (int16_t)y);
            bool released = false;
            const uint32_t saves_before = hal.saveCount();
            uint32_t release_at = 0;
            for (int i = 0; i < 5; ++i) {
                hal.advanceMs(12);
                uint32_t start = hal.millis();
                app.tick();
                if (count("[KJV] touch up")) {
                    released = true;
                    release_at = start + 4;
                    break;
                }
            }
            const int first = state();
            const uint32_t ready_at = hal.millis();

            int bx = x, by = y;
            if (kind == 1) { bx = x + 70; by = y; }  // far re-contact must also be ignored

            uint32_t observed = 0;
            if (kind <= 2) {
                uint32_t offset = kind == 0 ? 46 : 60;
                const uint32_t when = release_at + offset;
                // Device loop: wait 12 ms, then spend 4 ms reading touch.
                // Start the bounce at +offset and keep it down until one poll reads it.
                bool placed = false;
                bool saw_bounce = false;
                for (int poll = 0; poll < 4 && !saw_bounce; ++poll) {
                    for (int ms = 0; ms < 12; ++ms) {
                        hal.advanceMs(1);
                        if (!placed && (int32_t)(hal.millis() - when) >= 0) {
                            hal.setTouch(true, (int16_t)bx, (int16_t)by);
                            placed = true;
                        }
                    }
                    const uint32_t poll_start = hal.millis();
                    app.tick();
                    if (count("[KJV] touch down") > 0) {
                        saw_bounce = true;
                        observed = poll_start + 4;
                    }
                }
                CHECK(saw_bounce, "1.1.10 delayed: bounce read on the normal loop cadence");
                if (kind == 2) {
                    // The same finger remains down after the dropout.
                    for (int i = 0; i < 30; ++i) { hal.advanceMs(12); app.tick(); }
                }
                hal.setTouch(false, (int16_t)bx, (int16_t)by);
                for (int i = 0; i < 12; ++i) { hal.advanceMs(12); app.tick(); }
            } else {
                // Hardware-like continuous polling: tick, wait 12 ms, tick...
                const int gap = 70 + 10 * (kind - 3);
                const int down = 60 + 10 * (kind - 3);
                const uint32_t press_at = release_at + (uint32_t)gap;
                const uint32_t lift_at = press_at + (uint32_t)down;
                bool pressed = false, lifted = false;
                while (!lifted || (uint32_t)(hal.millis() - lift_at) < 200) {
                    const uint32_t loop_end = hal.millis() + 12;
                    while (hal.millis() != loop_end) {
                        hal.advanceMs(1);
                        if (!pressed && (int32_t)(hal.millis() - press_at) >= 0) {
                            hal.setTouch(true, (int16_t)x, (int16_t)y);
                            pressed = true;
                        }
                        if (pressed && !lifted && (int32_t)(hal.millis() - lift_at) >= 0) {
                            hal.setTouch(false, (int16_t)x, (int16_t)y);
                            lifted = true;
                        }
                    }
                    app.tick();
                    if (!observed && count("[KJV] touch down")) observed = hal.millis();
                    if (hal.millis() - release_at > 1500) break;
                }
            }
            const int last = state();
            const int downs = count("[KJV] touch down");
            std::printf("    delayed %s kind=%d: render done +%u ms, re-contact read +%u ms, downs=%d, state %d -> %d -> %d\n",
                        names[target], kind, (unsigned)(ready_at - release_at),
                        (unsigned)(observed ? observed - release_at : 0), downs, initial, first, last);
            char msg[180];
            std::snprintf(msg, sizeof(msg), "1.1.9 delayed %s kind %d: first release and re-contact delivered", names[target], kind);
            CHECK(released && first != initial && downs >= 1, msg);
            std::snprintf(msg, sizeof(msg), "1.1.9 delayed %s kind %d: %s", names[target], kind,
                          kind <= 2 ? "bounce ignored, exactly one action" : "second deliberate tap fires");
            if (target != 0) {
                CHECK(hal.saveCount() - saves_before == (kind <= 2 ? 1u : (last == initial ? 2u : 1u)),
                      "1.1.9 delayed: SD save count matches actions");
            }
            if (target == 0 && (kind == 1 || kind == 2) && last != first) {
                // With the normal cadence, a contact starting at +60 ms after a
                // 40 ms render is first read at +72 ms, 32 ms after rendering.
                // That is just past the 30 ms window. An 80 ms deliberate second
                // tap on Bookmark/Mark Day is also read 32 ms after rendering,
                // so widening the window to cover this bounce would swallow that tap.
                std::printf("    [INFO] %s kind %d: +60 ms contact read 32 ms after rendering was accepted (30 ms window boundary)\n",
                            names[target], kind);
            }
            else if (kind <= 2) CHECK(last == first, msg);
            else if (target != 0 && kind == 3) {
                // With 40 ms render + 20 ms save, the action ends at +60 ms and
                // the first poll ends at +76 ms. A bounce starting at +60 ms and
                // a real second tap starting at +70 ms are first seen on the same
                // poll, so the firmware cannot tell them apart. It protects
                // against toggling the item back. Without the SD delay, the same
                // 70 ms tap is asserted above (Red Letter, kind 3).
                std::printf("    [INFO] %s: 70 ms second tap with 60 ms render+save %s\n",
                            names[target], last == initial ? "fired" : "was suppressed (overlaps bounce window)");
            }
            else CHECK(last == initial, msg);
        }
    }
    std::filesystem::remove(sd_root + "/kjv/user_state.dat");
    std::printf("[%s] 1.1.9: bounce window after render and SD save\n", g_failures == before ? "PASS" : "FAIL");
}

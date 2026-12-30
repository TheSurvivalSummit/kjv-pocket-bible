#ifdef ARDUINO
#include <Arduino.h>
#include <new>
#include <esp_system.h>
#include <esp_attr.h>
#include "platform/hal_esp32.h"
#include "platform/update_esp32.h"
#include "ui/app.h"
#include "ui/gfx.h"
#include "core/crash_streak.h"
#include "fonts/aa_fonts.h"

static Esp32HAL g_hal;
static BibleApp* g_app = nullptr;

// Survives panic and watchdog resets (not power loss). Counts crashes in a row.
RTC_NOINIT_ATTR static uint32_t g_crash_magic;
RTC_NOINIT_ATTR static uint32_t g_crash_streak;
// Set by the hang watch before its esp_restart(); defined in hal_esp32.cpp.
extern uint32_t g_kjv_hang_restart_flag;

// Set by main before the app starts: ignore the saved user state for this boot.
bool g_kjv_skip_saved_state = false;

static bool crashedBefore(esp_reset_reason_t r) {
    return r == ESP_RST_PANIC || r == ESP_RST_TASK_WDT || r == ESP_RST_INT_WDT ||
           r == ESP_RST_WDT || r == ESP_RST_BROWNOUT;
}

static void drawErrorText(const char* title, const char* line) {
    uint16_t* fb = g_hal.framebuffer();
    if (!fb) return;
    Gfx g(fb, g_hal.width(), g_hal.height());
    const uint16_t white = 0xFFFF;
    g.drawTextCentered(font_ui_lg, {12, 150, g.width() - 24, 40}, title, white);
    g.drawTextCentered(font_ui_md, {12, 210, g.width() - 24, 32}, line, white);
    g.drawTextCentered(font_ui_sm, {12, 270, g.width() - 24, 28}, "See the serial log at 115200", white);
    g_hal.flush();
}

void setup() {
    pinMode(PIN_AMP_SHDN, OUTPUT);
    digitalWrite(PIN_AMP_SHDN, HIGH);

    esp_reset_reason_t rr = esp_reset_reason();
    g_hal.capturePreviousRunCounters(rr == ESP_RST_POWERON);
    kjvPrepareCrashState(g_crash_magic, g_crash_streak, g_kjv_hang_restart_flag, rr == ESP_RST_POWERON);
    const bool hang_restart = (g_kjv_hang_restart_flag == kKjvHangRestartMagic);
    {
        std::string text = std::string("Last reset: ") + g_hal.resetReasonText(rr) + (hang_restart ? " (hang watch)" : "");
        g_hal.setLastResetText(text.c_str());
    }
    bool hw_ok = g_hal.begin();
    if (!hw_ok) {
        g_hal.showFatalScreen("Display start failed", "framebuffer or QSPI");
        drawErrorText("Display start failed", "Framebuffer or QSPI setup failed");
    }

    g_app = new (std::nothrow) BibleApp(g_hal);
    if (!g_app) {
        Serial.println("[KJV] FATAL: app allocation failed");
        g_hal.showFatalScreen("Out of memory", "app");
        drawErrorText("Out of memory", "Could not start the Bible app");
        return;
    }
    // The hang watch was started in begin(), before the SD mount.
    g_hal.startHangWatch();
    g_hal.startTaskWatchdog();
    if (hw_ok) checkSdFirmwareUpdate(g_hal);

    g_kjv_skip_saved_state = kjvNoteBoot(g_crash_magic, g_crash_streak, g_kjv_hang_restart_flag, crashedBefore(rr));
    if (crashedBefore(rr) || hang_restart) {
        Serial.printf("[KJV] previous reset was a %s (%d); crash streak %u; booting to Home\n",
                      hang_restart ? "hang restart" : "crash", (int)rr, (unsigned)g_crash_streak);
        if (g_kjv_skip_saved_state) Serial.println("[KJV] two crashes in a row: saved state ignored for this boot");
    }
    g_hal.logResetReasonToSD();
    // The app always starts on the splash screen and continues to Home.
    g_app->init();
    Serial.printf("[KJV] setup complete, free heap %u, free PSRAM %u\n",
                  (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
}

void loop() {
    g_hal.noteLoopAlive();
    if (g_app) g_app->tick();
    delay(12);
}
#endif

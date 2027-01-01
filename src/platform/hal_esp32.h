#pragma once
#ifdef ARDUINO
#include "hal.h"
#include <esp_system.h>
#include "../config.h"
#include <driver/spi_master.h>
#include <FS.h>
#include <vector>
#include <string>
#include "touch_driver.h"

class Esp32HAL : public HAL {
public:
    Esp32HAL();
    bool begin();

    int width() const override { return landscape_ ? PANEL_H : PANEL_W; }
    int height() const override { return landscape_ ? PANEL_W : PANEL_H; }
    void setLandscape(bool landscape) override;
    bool isLandscape() const override { return landscape_; }
    uint16_t* framebuffer() override { return fb_; }
    void flush() override;

    void setBrightness(uint8_t pct) override;
    uint8_t getBrightness() const override { return brightness_; }
    void backlightOff();
    void showFatalScreen(const char* line1, const char* line2);
    void showBootScreen();
    // Called once per UI loop. If the backlight is off while the UI is not asleep,
    // turn it back on. The panel is never put to sleep by software after boot.
    // Single screen-power request from the UI, once per loop. The HAL backlight
    // state machine is the only writer of the backlight PWM.
    void applyScreenPower(ScreenPower want, uint8_t pct) override;
    std::string backlightReport() const;
    uint32_t touchI2cErrors() const override { return touch_.i2cErrors(); }
    uint32_t touchRedetects() const override { return touch_.redetects(); }
    uint32_t touchWrites() const override;
    std::string touchReport() const;
    uint32_t boot_screen_ms_ = 0;
    bool displayReady() const { return fb_ && dma_buf_ && qspi_; }
    const char* sdStatus() const { return sd_status_; }
    uint32_t sdCardMB() const { return sd_card_mb_; }
    const char* sdMode() const { return sd_mode_; }
    const char* sdCardType() const override;
    const char* sdFilesystem() const override;
    const char* sdPinLevels() const;
    std::vector<std::string> sdAttempts() const;
    static fs::FS& activeSD();
    std::string memoryReport() const override;
    bool takeDisplayRestored() override { bool r = display_restored_; display_restored_ = false; return r; }
    std::string heapLine(int which) const;
    bool boot_sd_ok_ = false;
#ifdef KJV_DIAGNOSTIC
    std::vector<std::string> sdFileReport() const;
#endif
    void noteLoopAlive();
    void startHangWatch();
    // Subscribe the loop task to the hardware task watchdog (12 s, panic = reset).
    void startTaskWatchdog();
    volatile uint32_t loop_alive_ms_ = 0;
    volatile bool loop_started_ = false;
    // >0 while a blocking SD call is in progress. The hang watch allows a longer
    // stall while this is set, so one slow SD call on a bad card is not a "hang".
    volatile uint32_t sd_io_depth_ = 0;
    const char* lastResetText() const override;
    std::string bootDmaReport() const;
    std::string bootDmaShort() const;
    bool showHangScreen();
    // Append the previous reset reason to /kjv/last_reset.txt (keeps the last 20 boots).
    void logResetReasonToSD();
    void capturePreviousRunCounters(bool power_on);
    void setLastResetText(const char* t) { reset_text_ = t ? t : ""; }
    static const char* resetReasonText(esp_reset_reason_t r);

    TouchEvent pollTouch() override;
    bool isHomeButtonPressed() override;

    uint32_t millis() const override;
    uint64_t micros() const override;
    void delayMs(uint32_t ms) override;
    void serviceWatchdog() override;
    void enterLightSleep() override;
    void enterDeepSleep() override;
    int batteryPercent() override;
    int dayOfYear() override;

    bool sdReady() const override { return sd_ok_; }
    bool mountSD() override;
    bool sdMountAttempted() const override { return true; }
    bool fileExists(const char* path) override;
    size_t fileSize(const char* path) override;
    bool readFileRange(const char* path, size_t offset, void* dst, size_t len) override;
    bool writeFileAtomic(const char* path, const void* src, size_t len) override;

private:
    spi_device_handle_t qspi_ = nullptr;
    uint16_t* fb_ = nullptr;       // Logical framebuffer in PSRAM (320x480 RGB565)
    uint16_t* dma_buf_ = nullptr;  // DMA-capable strip buffer in internal RAM
    bool display_restored_ = false;
    bool heap_recovery_done_ = false;
    void allocateDisplayBuffers(bool minimal = false);
    void growDisplayStrip();
    void flushLocked();
    unsigned boot_dma_before_sd_ = 0, boot_dma_after_sd_ = 0, boot_dma_after_strip_ = 0;
    bool mountSDInternal();
    size_t strip_rows_ = 0;
    size_t bus_rows_limit_ = 2;   // max rows per QSPI transaction the bus allows
    bool reinitQspiBus(size_t rows);
    ScreenPower power_ = ScreenPower::Awake;
    bool power_valid_ = false;
    uint8_t power_pct_ = 70;
    uint32_t bl_transitions_ = 0;
    uint32_t bl_off_count_ = 0;
    uint32_t backlightDutyFor(uint8_t pct) const;
    void driveBacklight(ScreenPower want, uint8_t pct, const char* why);
    bool asleep_ = false;
    bool touch_prev_down_ = false;
    uint32_t flush_errors_ = 0;
    uint32_t flush_count_ = 0;
    const char* sd_status_ = "not mounted";
    const char* sd_mode_ = "none";
    uint32_t sd_card_mb_ = 0;
    bool landscape_ = false;
    bool sd_ok_ = false;
    uint8_t brightness_ = 70;
    TouchDriver touch_;
    bool hang_shown_ = false;
    std::string reset_text_;

    void initDisplay();
    void qspiWriteCmd(uint8_t cmd, const uint8_t* data, size_t len);
    void setWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
};
#endif

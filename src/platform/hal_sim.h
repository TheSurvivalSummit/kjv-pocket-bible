#pragma once
#include "hal.h"
#include "../config.h"
#include "touch_driver.h"
#include "touch_chip_sim.h"
#include <vector>
#include <string>
#include <memory>

class SimHAL : public HAL {
public:
    explicit SimHAL(const std::string& sd_root, bool sd_present = true);

    int width() const override { return landscape_ ? PANEL_H : PANEL_W; }
    int height() const override { return landscape_ ? PANEL_W : PANEL_H; }
    void setLandscape(bool landscape) override;
    bool isLandscape() const override { return landscape_; }
    uint16_t* framebuffer() override { return fb_.data(); }
    void flush() override { flush_count_++; sim_ms_ += flush_delay_ms_; }

    void setBrightness(uint8_t pct) override { if (sim_backlight_off_ || brightness_ != pct) ++bl_writes_; brightness_ = pct; sim_backlight_off_ = false; }
    uint8_t getBrightness() const override { return sim_backlight_off_ ? 0 : brightness_; }
    void backlightOff() override { if (!sim_backlight_off_) { ++bl_writes_; ++bl_offs_; } sim_backlight_off_ = true; }
    bool backlightIsOff() const { return sim_backlight_off_; }
    uint32_t touchI2cErrors() const override { return touch_->i2cErrors(); }
    uint32_t touchRedetects() const override { return touch_->redetects(); }
    uint32_t touchWrites() const override { return chip_->writesTo55(); }

    // Runs the REAL touch driver (touch_driver.cpp) against the modelled ST77922 chip.
    TouchEvent pollTouch() override { chip_->setMillis(sim_ms_); sim_ms_ += 4; return touch_->poll(landscape_); }  // I2C read takes ~4 ms
    bool isHomeButtonPressed() override { return home_btn_; }

    uint32_t millis() const override { return sim_ms_; }
    uint64_t micros() const override;
    void delayMs(uint32_t ms) override { sim_ms_ += ms; }
    void serviceWatchdog() override { watchdog_services_++; }
    uint32_t watchdogServices() const override { return watchdog_services_; }
    void enterLightSleep() override { slept_ = true; }
    void enterDeepSleep() override { backlightOff(); if (!fb_.empty()) std::fill(fb_.begin(), fb_.end(), (uint16_t)0); deep_slept_ = true; deep_sleep_count_++; }
    int batteryPercent() override { return 92; }
    int dayOfYear() override { return day_of_year_; }

    bool sdReady() const override { return sd_present_; }
    bool mountSD() override { return sd_present_; }
    bool fileExists(const char* path) override;
    size_t fileSize(const char* path) override;
    bool readFileRange(const char* path, size_t offset, void* dst, size_t len) override;
    bool writeFileAtomic(const char* path, const void* src, size_t len) override;

    // Simulator control helpers
    void setSDPresent(bool present) { sd_present_ = present; }
    void setDayOfYear(int d) { day_of_year_ = d; }
    // Finger on the modelled chip, in logical screen coordinates.
    void setTouch(bool down, int16_t x, int16_t y);
    void advanceMs(uint32_t ms) { sim_ms_ += ms; }
    uint32_t flushCount() const { return flush_count_; }
    void setLatency(uint32_t flush_ms, uint32_t save_ms) { flush_delay_ms_ = flush_ms; save_delay_ms_ = save_ms; }
    uint32_t saveCount() const { return save_count_; }
    uint32_t backlightWrites() const { return bl_writes_; }
    uint32_t backlightOffs() const { return bl_offs_; }
    bool deepSlept() const { return deep_slept_; }
    uint32_t deepSleepCount() const { return deep_sleep_count_; }
    bool savePNG(const std::string& png_path) const;

    // Hardware model access for tests
    St77922TouchChipSim& chip() { return *chip_; }
    TouchDriver& touchDriver() { return *touch_; }
    const std::vector<BootStep>& bootOrder() const { return boot_order_; }
    // Re-run the shared boot sequence with touch deliberately placed before the display
    // (the v1.1.1 order) to prove the model reproduces the freeze.
    void rebootWithTouchBeforeDisplay();

private:
    void boot(bool touch_before_display);

    std::string sd_root_;
    bool sd_present_ = true;
    bool landscape_ = false;
    uint8_t brightness_ = 70;
    uint32_t bl_writes_ = 0, bl_offs_ = 0;
    bool sim_backlight_off_ = false;
    uint32_t sim_ms_ = 0;
    int day_of_year_ = 364; // Dec 30
    uint32_t flush_count_ = 0;
    uint32_t flush_delay_ms_ = 0, save_delay_ms_ = 0, save_count_ = 0;
    uint32_t watchdog_services_ = 0;
    bool slept_ = false;
    bool deep_slept_ = false;
    uint32_t deep_sleep_count_ = 0;
    bool home_btn_ = false;
    std::vector<uint16_t> fb_;
    std::unique_ptr<St77922TouchChipSim> chip_;
    std::unique_ptr<TouchDriver> touch_;
    std::vector<BootStep> boot_order_;

    std::string resolvePath(const char* path) const;
};

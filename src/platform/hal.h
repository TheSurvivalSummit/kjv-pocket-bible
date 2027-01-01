#pragma once
#include <cstdint>

// Screen power as requested by the UI. Sleep is the only state with the backlight off.
enum class ScreenPower : uint8_t { Awake, Dim, Sleep };
#include <cstddef>
#include <string>

struct TouchEvent {
    bool down = false;
    int16_t x = 0;
    int16_t y = 0;
    // Set when the driver gave up on a press (repeated I2C errors or a lost
    // controller) instead of seeing the finger lift. The UI must cancel the
    // gesture instead of treating this as a tap.
    bool cancelled = false;
    // True when "not down" came from a successful controller read, i.e. the
    // finger is confirmed lifted. False for releases forced by I2C errors.
    bool up_confirmed = false;
};

class HAL {
public:
    virtual ~HAL() = default;

    // Display framebuffer (RGB565, native endian in memory; driver byte-swaps on QSPI)
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual void setLandscape(bool landscape) = 0;
    virtual bool isLandscape() const = 0;
    virtual uint16_t* framebuffer() = 0;
    virtual void flush() = 0;

    // Backlight brightness 0..100 (0 = off / sleep)
    virtual void setBrightness(uint8_t pct) = 0;
    virtual uint8_t getBrightness() const = 0;
    // Turn the backlight fully off. Only for intentional sleep.
    virtual void backlightOff() { setBrightness(0); }
    // One screen-power request per UI loop: Sleep turns the backlight off, Awake
    // and Dim turn it on at pct. Default maps onto the older calls.
    virtual void applyScreenPower(ScreenPower want, uint8_t pct) {
        if (want == ScreenPower::Sleep) backlightOff();
        else setBrightness(pct);
    }

    // Touch & hardware button
    virtual TouchEvent pollTouch() = 0;
    virtual bool isHomeButtonPressed() = 0;

    // Power / timing
    virtual uint32_t millis() const = 0;
    virtual uint64_t micros() const = 0;
    virtual void delayMs(uint32_t ms) = 0;
    // Feed the task watchdog (and let other tasks run) from inside long loops.
    virtual void serviceWatchdog() {}
    virtual uint32_t watchdogServices() const { return 0; }
    virtual void enterLightSleep() = 0;
    virtual void enterDeepSleep() { backlightOff(); }
    virtual int batteryPercent() = 0; // -1 if unknown / USB powered
    virtual int dayOfYear() = 0;      // 1..366 if RTC/time known, else 0

    // SD Card file I/O (paths like "/kjv/kjv.bin")
    virtual bool sdReady() const = 0;
    virtual bool mountSD() = 0;
    virtual bool sdMountAttempted() const { return false; }
    virtual std::string memoryReport() const { return ""; }
    virtual bool takeDisplayRestored() { return false; }
    virtual const char* sdFilesystem() const { return "unknown"; }
    virtual const char* sdCardType() const { return "none"; }
    virtual bool fileExists(const char* path) = 0;
    virtual size_t fileSize(const char* path) = 0;
    virtual bool readFileRange(const char* path, size_t offset, void* dst, size_t len) = 0;
    virtual bool writeFileAtomic(const char* path, const void* src, size_t len) = 0;
    // Short text for the previous reset ("BROWNOUT", "PANIC / exception", ...), shown
    // in small text on the splash screen. Empty when unknown (simulator).
    virtual const char* lastResetText() const { return ""; }
    // Touch bus health: I2C read errors, re-detect attempts, data writes to the touch chip.
    virtual uint32_t touchI2cErrors() const { return 0; }
    virtual uint32_t touchRedetects() const { return 0; }
    virtual uint32_t touchWrites() const { return 0; }
};

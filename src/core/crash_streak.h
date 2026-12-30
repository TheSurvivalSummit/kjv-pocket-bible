#pragma once
#include <cstdint>

// Crash-streak bookkeeping, shared by main.cpp (device) and the host tests.
// The streak lives in RTC memory that survives resets but not power loss.
static constexpr uint32_t kKjvCrashMagic = 0x4B4A5635u;        // "KJV5"
static constexpr uint32_t kKjvHangRestartMagic = 0x48414E47u;  // "HANG"

// Initialise at the start of every boot, before the hang watch runs, so a hang
// during the first power-on boot is also recorded.
inline void kjvPrepareCrashState(uint32_t& magic, uint32_t& streak, uint32_t& hang_flag, bool fresh_power) {
    if (fresh_power) {
        magic = kKjvCrashMagic;
        streak = 0;
        hang_flag = 0;
    } else if (magic != kKjvCrashMagic) {
        magic = kKjvCrashMagic;
        streak = 0;
        if (hang_flag != kKjvHangRestartMagic) hang_flag = 0;
    }
}

// Called by the hang watch right before it restarts the chip with esp_restart().
// esp_restart() reports ESP_RST_SW, which is not a crash reason, so the flag is
// what lets the next boot count the hang.
inline void kjvMarkHangRestart(uint32_t& hang_flag) { hang_flag = kKjvHangRestartMagic; }

// Called once at boot. hardware_crash is true for panic, watchdog and brownout resets.
// Returns true when the saved user state should be ignored for this boot
// (two crashes or hangs in a row). The flag is consumed.
inline bool kjvNoteBoot(uint32_t& magic, uint32_t& streak, uint32_t& hang_flag, bool hardware_crash) {
    kjvPrepareCrashState(magic, streak, hang_flag, false);
    const bool hang = (hang_flag == kKjvHangRestartMagic);
    hang_flag = 0;
    if (hardware_crash || hang) {
        if (streak < 1000) streak++;
        return streak >= 2;
    }
    streak = 0;
    return false;
}

#pragma once
#include "touch_io.h"
#include "hal.h"

enum class TouchKind : uint8_t { NONE, ST77922, FT, GT911 };

// The real touch driver used by the firmware (Esp32HAL) and the simulator (SimHAL).
// Shared by the main firmware and the diagnostic firmware.
// Freenove treats any report with "With Coord." (info bit 3) as a touch. A point
// with its Valid bit set takes priority; otherwise use the first point whose
// coordinates are on the panel. The tested board reports touches with Valid clear.
struct St77922Point {
    bool pressed = false;
    int x = 0;
    int y = 0;
    int index = 0;
};
inline St77922Point decodeSt77922(uint8_t info, const uint8_t* buf, uint8_t npts, int panel_w, int panel_h) {
    St77922Point fallback{};
    if (!(info & 0x08)) return fallback;
    for (uint8_t i = 0; i < npts; ++i) {
        const uint8_t* pt = buf + i * 7;
        int rx = ((pt[0] & 0x3F) << 8) | pt[1];
        int ry = ((pt[2] & 0x3F) << 8) | pt[3];
        if (pt[0] & 0x80) {
            St77922Point p{};
            p.pressed = true; p.x = rx; p.y = ry; p.index = i;
            return p;
        }
        if (!fallback.pressed && (rx || ry) && rx < panel_w && ry < panel_h) {
            fallback.pressed = true; fallback.x = rx; fallback.y = ry; fallback.index = i;
        }
    }
    return fallback;
}

class TouchDriver {
public:
    explicit TouchDriver(TouchIo& io) : io_(io) {}

    // Call only after the display has been initialised (see runHardwareBoot).
    void beginAfterDisplay();
    TouchEvent poll(bool landscape);

    TouchKind kind() const { return kind_; }
    uint8_t maxPoints() const { return max_pts_; }
    const char* name() const { return name_; }
    uint32_t detectAttempts() const { return detect_attempts_; }
    uint32_t i2cErrors() const { return errors_; }
    uint32_t redetects() const { return redetects_; }
    // Register writes that carry data (not the register address of a read).
    // Must stay 0 on the ST77922: see gt911Clear guard in the I/O layer.
    uint32_t dataWrites() const { return data_writes_; }
    uint32_t redetectIntervalMs() const { return redetect_interval_ms_; }

private:
    void initTouch();
    void detectTouch();
    bool readSt77922(TouchEvent& te, bool landscape);
    bool readFt(TouchEvent& te, bool landscape);
    bool readGt911(TouchEvent& te, bool landscape);
    static void mapTouch(TouchEvent& te, int rx, int ry, bool landscape);

    TouchEvent holdLast();

    TouchIo& io_;
    TouchKind kind_ = TouchKind::NONE;
    uint8_t addr_ = 0;
    const char* name_ = "none";
    uint8_t max_pts_ = 5;
    bool prev_down_ = false;
    uint32_t errors_ = 0;
    uint32_t last_detect_ms_ = 0;
    uint32_t detect_attempts_ = 0;
    bool began_ = false;
    bool read_error_ = false;
    TouchEvent last_{};
    uint32_t consecutive_errors_ = 0;
    uint32_t error_start_ms_ = 0;
    bool forced_cancel_ = false;
    uint32_t redetects_ = 0;
    uint32_t data_writes_ = 0;
    uint32_t redetect_interval_ms_ = 1000;
};

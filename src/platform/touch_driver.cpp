#include "touch_driver.h"
#include "../config.h"
#include <cstdio>
#include <cstring>

void TouchDriver::beginAfterDisplay() {
    began_ = true;
    initTouch();
    detectTouch();
}

void TouchDriver::initTouch() {
    // Same sequence and timing as Freenove ST77922_TOUCH::init()/reset().
    io_.resetTouchController();
    io_.delayMs(20);  // ST77922 TDDI protocol 5.1: touch controller needs ~20 ms after reset

    uint8_t st = 0xFF;
    bool ok = false;
    for (int tries = 0; tries < 30; ++tries) {
        if (io_.readReg16(TOUCH_I2C_ADDR, 0x0001, &st, 1)) {
            ok = true;
            if ((st & 0x0F) == 0) break;
        }
        io_.delayMs(10);
    }
    uint8_t mp = 0;
    if (ok && io_.readReg16(TOUCH_I2C_ADDR, 0x0009, &mp, 1) && mp >= 1 && mp <= 10) max_pts_ = mp;
    char line[160];
    std::snprintf(line, sizeof(line), "[KJV] touch ST77922 @0x55: %s, status=0x%02X, max points=%u (init after display)",
                  ok ? "responding" : "NOT RESPONDING", st, (unsigned)max_pts_);
    io_.log(line);
}

void TouchDriver::detectTouch() {
    ++detect_attempts_;
    last_detect_ms_ = io_.millis();
    kind_ = TouchKind::NONE;
    addr_ = 0;
    name_ = "none";
    if (io_.probe(0x55)) {
        kind_ = TouchKind::ST77922;
        addr_ = 0x55;
        name_ = "ST77922";
        // Re-read max points in case init ran before the controller answered.
        uint8_t mp = 0;
        if (io_.readReg16(TOUCH_I2C_ADDR, 0x0009, &mp, 1) && mp >= 1 && mp <= 10) max_pts_ = mp;
    } else if (io_.probe(0x38)) {
        kind_ = TouchKind::FT;
        addr_ = 0x38;
        name_ = "FT6336/FT5x06";
    } else if (io_.probe(0x5D)) {
        kind_ = TouchKind::GT911;
        addr_ = 0x5D;
        name_ = "GT911";
    } else if (io_.probe(0x14)) {
        kind_ = TouchKind::GT911;
        addr_ = 0x14;
        name_ = "GT911";
    }
    char line[128];
    std::snprintf(line, sizeof(line), "[KJV] touch controller: %s addr=0x%02X INT47=%d",
                  name_, addr_, io_.intLevel());
    io_.log(line);
    if (kind_ == TouchKind::ST77922) {
        std::snprintf(line, sizeof(line), "[KJV] touch max points=%u (reading %u bytes per report)",
                      (unsigned)max_pts_, (unsigned)max_pts_ * 7);
        io_.log(line);
    }
}

void TouchDriver::mapTouch(TouchEvent& te, int rx, int ry, bool landscape) {
    te.down = true;
    if (!landscape) {
        te.x = (int16_t)rx;
        te.y = (int16_t)ry;
    } else {
        te.x = (int16_t)ry;
        te.y = (int16_t)(PANEL_W - 1 - rx);
    }
}

bool TouchDriver::readSt77922(TouchEvent& te, bool landscape) {
    uint8_t info = 0;
    if (!io_.readReg16(TOUCH_I2C_ADDR, 0x0010, &info, 1)) {
        if ((errors_++ % 500) == 0) {
            char line[96];
            std::snprintf(line, sizeof(line), "[KJV] touch I2C read error (count %u)", (unsigned)errors_);
            io_.log(line);
        }
        read_error_ = true;
        return false;
    }
    if (!(info & 0x08)) return false;  // "With Coord." not set: no new coordinate report

    // ST77922 TDDI Interface Protocol 6.6: when "With Coord." is 1 the host must read
    // through the last register of the last supported point (7 bytes per point) or the
    // controller never clears the report. Freenove reads 7*max_points (ST77922_Touch.cpp:82).
    const uint8_t npts = (max_pts_ >= 1 && max_pts_ <= 10) ? max_pts_ : 5;
    uint8_t buf[70] = {0};
    if (!io_.readReg16(TOUCH_I2C_ADDR, 0x0014, buf, (size_t)npts * 7)) {
        ++errors_;
        read_error_ = true;
        return false;
    }

    St77922Point p = decodeSt77922(info, buf, npts, PANEL_W, PANEL_H);
    if (!p.pressed) return false;
    mapTouch(te, p.x, p.y, landscape);
    return true;
}

TouchEvent TouchDriver::holdLast() {
    return last_;
}

bool TouchDriver::readFt(TouchEvent& te, bool landscape) {
    uint8_t d[5] = {0};
    if (!io_.readReg8(0x38, 0x02, d, 5)) { ++errors_; read_error_ = true; return false; }
    uint8_t n = d[0] & 0x0F;
    if (n == 0 || n > 5) return false;
    int rx = ((d[1] & 0x0F) << 8) | d[2];
    int ry = ((d[3] & 0x0F) << 8) | d[4];
    mapTouch(te, rx, ry, landscape);
    return true;
}

bool TouchDriver::readGt911(TouchEvent& te, bool landscape) {
    uint8_t st = 0;
    if (!io_.gt911Read(addr_, 0x814E, &st, 1)) { ++errors_; read_error_ = true; return false; }
    bool down = false;
    if (st & 0x80) {
        uint8_t n = st & 0x0F;
        if (n > 0) {
            uint8_t pt[4] = {0};
            if (io_.gt911Read(addr_, 0x8150, pt, 4)) {
                int rx = pt[0] | (pt[1] << 8);
                int ry = pt[2] | (pt[3] << 8);
                mapTouch(te, rx, ry, landscape);
                down = true;
            } else {
                ++errors_;
                read_error_ = true;
            }
        }
        // GT911 only. Never send this GT911 register write to the ST77922 TDDI (0x55),
        // which drives both touch and the display.
        if (kind_ == TouchKind::GT911 && addr_ != 0x55) io_.gt911Clear(addr_);
    }
    return down;
}

TouchEvent TouchDriver::poll(bool landscape) {
    TouchEvent te{};
    // If the controller was not found at boot (for example it was still starting up),
    // look again at most once per second instead of disabling touch for good.
    if (kind_ == TouchKind::NONE && began_) {
        uint32_t now = io_.millis();
        if ((uint32_t)(now - last_detect_ms_) >= redetect_interval_ms_) {
            ++redetects_;
            detectTouch();  // read-only: address probe plus register reads
            // Back off 1 s, 2 s, 5 s, then 10 s max, so a flaky bus is not hammered.
            if (kind_ == TouchKind::NONE) {
                redetect_interval_ms_ = redetect_interval_ms_ < 2000 ? 2000 : (redetect_interval_ms_ < 5000 ? 5000 : 10000);
            } else {
                redetect_interval_ms_ = 1000;
            }
            if (kind_ != TouchKind::NONE) {
                char line[96];
                std::snprintf(line, sizeof(line), "[KJV] touch controller found on retry #%u", (unsigned)detect_attempts_);
                io_.log(line);
            }
        }
    }
    bool down = false;
    read_error_ = false;
    switch (kind_) {
        case TouchKind::ST77922: down = readSt77922(te, landscape); break;
        case TouchKind::FT: down = readFt(te, landscape); break;
        case TouchKind::GT911: down = readGt911(te, landscape); break;
        default: break;
    }
    // A short I2C glitch says nothing about whether the finger was lifted.
    // Keep the previous state briefly, but release if the errors persist.
    // A forced release is reported once, flagged as cancelled, so the UI drops
    // the gesture instead of turning the last coordinates into a tap.
    auto cancelledRelease = [&]() {
        TouchEvent c{};
        if (forced_cancel_) {
            forced_cancel_ = false;
            c.cancelled = true;
        }
        return c;
    };
    if (kind_ == TouchKind::NONE) {
        // No controller to read from: this says nothing about the finger. Report
        // "up" but never a confirmed lift, so a forced-release suppression stays
        // until a real successful read sees the finger lifted.
        TouchEvent c = cancelledRelease();
        c.up_confirmed = false;
        return c;
    }
    if (read_error_) {
        uint32_t now = io_.millis();
        if (consecutive_errors_ == 0) error_start_ms_ = now;
        ++consecutive_errors_;
        uint32_t elapsed = (uint32_t)(now - error_start_ms_);
        if (consecutive_errors_ < 5 && elapsed < 100 && last_.down) return holdLast();

        if (last_.down || prev_down_) {
            last_ = TouchEvent{};
            prev_down_ = false;
            forced_cancel_ = true;
            char released[112];
            std::snprintf(released, sizeof(released),
                          "[KJV] touch up (t=%lu ms, released after repeated I2C errors)", (unsigned long)now);
            io_.log(released);
        }
        if (elapsed >= 1000) {
            kind_ = TouchKind::NONE;
            addr_ = 0;
            name_ = "none";
            last_detect_ms_ = now;
            redetect_interval_ms_ = 1000;  // first re-detect after 1 s, then back off
            consecutive_errors_ = 0;
            io_.log("[KJV] touch controller stopped responding; will re-detect");
        }
        return cancelledRelease();
    }
    consecutive_errors_ = 0;
    char line[128];
    if (!down) {
        last_ = TouchEvent{};
        if (prev_down_) {
            std::snprintf(line, sizeof(line), "[KJV] touch up (t=%lu ms)", (unsigned long)io_.millis());
            io_.log(line);
        }
        prev_down_ = false;
        te.down = false;
        te.up_confirmed = true;
        if (forced_cancel_) {
            // The finger really lifted after a forced release: nothing to cancel.
            forced_cancel_ = false;
        }
        return te;
    }
    if (!prev_down_) {
        std::snprintf(line, sizeof(line), "[KJV] touch down %s (%d,%d) t=%lu ms",
                      name_, te.x, te.y, (unsigned long)io_.millis());
        io_.log(line);
    }
    prev_down_ = true;
    last_ = te;
    return te;
}

#include "touch_chip_sim.h"
#include <cstdio>
#include <cstring>

void St77922TouchChipSim::updateReport() {
    // The controller only loads a new report once the previous one was read in full.
    if (with_coord_) return;
    if (pending_release_) {
        pending_release_ = false;
        report_valid_ = false;
        with_coord_ = true;
        return;
    }
    if (pending_down_) {
        pending_down_ = false;
        x_ = pend_x_; y_ = pend_y_;
        report_valid_ = true;
        with_coord_ = true;
        return;
    }
    if (finger_down_) {
        report_valid_ = true;
        with_coord_ = true;
    }
}

void St77922TouchChipSim::fingerDown(int x, int y) {
    finger_down_ = true;
    if (with_coord_) { pending_down_ = true; pend_x_ = x; pend_y_ = y; return; }
    x_ = x; y_ = y;
    report_valid_ = true;
    with_coord_ = true;
}

void St77922TouchChipSim::injectRawReport(uint8_t info, const uint8_t point[7]) {
    raw_ = true;
    raw_info_ = info;
    std::memset(raw_pt_, 0, sizeof(raw_pt_));
    std::memcpy(raw_pt_, point, 7);
    with_coord_ = (info & 0x08) != 0;
}

void St77922TouchChipSim::fingerUp() {
    if (!finger_down_) return;
    finger_down_ = false;
    if (valid_clear_mode_) {
        // Freenove-style: no further coordinate reports after the finger lifts.
        return;
    }
    if (with_coord_) { pending_release_ = true; return; }
    report_valid_ = false;  // release report: With Coord. set, Valid clear, last coordinates kept
    with_coord_ = true;
}

bool St77922TouchChipSim::probe(uint8_t addr) {
    if (addr == 0x55) ++probes_to_55_;
    if (addr == 0x55) return sleep_out_ && !offline_;
    return addr == 0x18 || addr == 0x28;  // other on-board I2C devices seen in the diagnostic
}

uint8_t St77922TouchChipSim::regByte(uint16_t reg) const {
    if (raw_) {
        if (reg == 0x0010) return with_coord_ ? raw_info_ : (uint8_t)(raw_info_ & ~0x08);
        if (reg >= 0x0014 && reg < 0x0014 + 7 * MAX_POINTS) return raw_pt_[reg - 0x0014];
    }
    switch (reg) {
        case 0x0001: return 0x00;
        case 0x0009: return MAX_POINTS;
        case 0x0010: return with_coord_ ? 0x08 : 0x00;
        default: break;
    }
    if (reg >= 0x0014 && reg < 0x0014 + 7 * MAX_POINTS) {
        uint16_t off = (uint16_t)(reg - 0x0014);
        if (off / 7 != 0) return 0x00;  // only point 0 is used
        switch (off % 7) {
            case 0: return (uint8_t)(((report_valid_ && !valid_clear_mode_) ? 0x80 : 0x00) | ((x_ >> 8) & 0x3F));
            case 1: return (uint8_t)(x_ & 0xFF);
            case 2: return (uint8_t)((y_ >> 8) & 0x3F);
            case 3: return (uint8_t)(y_ & 0xFF);
            case 4: return 0x06;
            default: return 0x00;
        }
    }
    return 0x00;
}

bool St77922TouchChipSim::readReg16(uint8_t addr, uint16_t reg, uint8_t* buf, size_t len) {
    if (addr == 0x55) ++reads_to_55_;
    if (addr != 0x55 || !sleep_out_) return false;
    if (offline_) { std::memset(buf, 0, len); return false; }
    if (fail_count_ > 0 && reg == fail_reg_) {
        --fail_count_;
        std::memset(buf, 0, len);  // the board driver also zeroes the buffer before reading
        return false;
    }
    for (size_t i = 0; i < len; ++i) buf[i] = regByte((uint16_t)(reg + i));

    const uint16_t last_reg = (uint16_t)(0x0014 + 7 * MAX_POINTS - 1);  // 0x0036 for 5 points
    const uint32_t end = (uint32_t)reg + (len ? (uint32_t)len - 1 : 0);
    if (reg >= 0x0014 && reg <= last_reg) last_point_read_len_ = len;
    if (with_coord_ && end >= last_reg && reg <= last_reg) {
        ++full_reads_;
        with_coord_ = false;
        if (raw_) {
            // The raw report stays available until the test ends it (held touch).
            with_coord_ = true;
        } else {
            updateReport();
        }
    } else if (with_coord_ && reg >= 0x0014 && reg <= last_reg) {
        ++short_reads_;
    }
    return true;
}

bool St77922TouchChipSim::readReg8(uint8_t, uint8_t, uint8_t*, size_t) { return false; }

void St77922TouchChipSim::resetTouchController() {
    // Freenove timing: RST high, low 100 ms, high 100 ms.
    now_ms_ += 200;
}

void St77922TouchChipSim::log(const char* line) {
    log_.push_back(line ? line : "");
    std::printf("%s\n", line ? line : "");
}

bool St77922TouchChipSim::logContains(const std::string& s) const {
    for (const auto& l : log_) if (l.find(s) != std::string::npos) return true;
    return false;
}

std::string St77922TouchChipSim::logText() const {
    std::string s;
    for (const auto& l : log_) { s += l; s += "\n"; }
    return s;
}

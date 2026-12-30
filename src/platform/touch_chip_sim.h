#pragma once
#include "touch_io.h"
#include <string>
#include <vector>

// Model of the ST77922 TDDI touch controller on the Freenove FNK0104N, built from
// the Sitronix "ST77922 TDDI Interface Protocol V01.00" and diagnostic photos from a real board:
//  - the touch side does not ACK on I2C (0x55) until the display init sends Sleep Out (0x11)
//  - a coordinate report sets "With Coord." (0x0010 bit 3); it is cleared only when the
//    host reads through the last register of the last supported point (7 * max points)
//  - while a report is unread, the controller does not update it
//  - default mode: a pressed point carries Valid (bit 7 of its first byte); the release
//    report has "With Coord." set and Valid clear, keeping the last coordinates
//  - Freenove-style mode: held presses are reported with "With Coord." set and the Valid
//    bit CLEAR, as in diagnostic photos from a real board (info=08 pt=00 51 01 3A 06 00 00);
//    after release the controller stops sending coordinate reports
class St77922TouchChipSim : public TouchIo {
public:
    static constexpr uint8_t MAX_POINTS = 5;

    // Panel / display side
    void displaySleepOut() { sleep_out_ = true; }
    void touchReset() { }  // reset does not change the sleep-out requirement
    bool sleepOut() const { return sleep_out_; }

    // Finger side (physical panel coordinates, portrait)
    void fingerDown(int x, int y);
    void fingerUp();
    bool fingerIsDown() const { return finger_down_; }

    // Freenove-style reports: held presses carry coordinates with the Valid bit clear.
    void setValidClearMode(bool on) { valid_clear_mode_ = on; }
    // Load an exact register report, independent of the finger model.
    void injectRawReport(uint8_t info, const uint8_t point[7]);
    void endRawReport() { raw_ = false; with_coord_ = false; }
    // Make the next reads of a register fail (register address as read by the driver).
    void failNextReads(uint16_t reg, int count) { fail_reg_ = reg; fail_count_ = count; }

    // Simulate the whole touch controller disappearing from and returning to the bus.
    void setOffline(bool off) { offline_ = off; }

    // Inspection
    bool withCoord() const { return with_coord_; }
    size_t lastPointReadLen() const { return last_point_read_len_; }
    uint32_t shortReads() const { return short_reads_; }
    uint32_t fullReads() const { return full_reads_; }
    const std::vector<std::string>& logLines() const { return log_; }
    void clearLog() { log_.clear(); }
    bool logContains(const std::string& s) const;
    std::string logText() const;

    // TouchIo
    bool probe(uint8_t addr) override;
    bool readReg16(uint8_t addr, uint16_t reg, uint8_t* buf, size_t len) override;
    bool readReg8(uint8_t addr, uint8_t reg, uint8_t* buf, size_t len) override;
    bool gt911Read(uint8_t addr, uint16_t reg, uint8_t* buf, size_t len) override { (void)addr; (void)reg; (void)buf; (void)len; return false; }
    void gt911Clear(uint8_t addr) override { if (addr == 0x55) ++writes_to_55_; }
    // Data writes (not register-address bytes of a read, not address probes) seen at 0x55.
    uint32_t writesTo55() const { return writes_to_55_; }
    // Number of probe/read transactions addressed to 0x55, for backoff checks.
    uint32_t probesTo55() const { return probes_to_55_; }
    uint32_t readsTo55() const { return reads_to_55_; }
    void resetTouchController() override;
    void delayMs(uint32_t ms) override { now_ms_ += ms; }
    uint32_t millis() override { return now_ms_; }
    int intLevel() override { return with_coord_ ? 0 : 1; }
    void log(const char* line) override;

    void setMillis(uint32_t ms) { now_ms_ = ms; }
    void advanceMs(uint32_t ms) { now_ms_ += ms; }

private:
    void updateReport();
    uint8_t regByte(uint16_t reg) const;

    bool offline_ = false;
    uint32_t writes_to_55_ = 0;
    uint32_t probes_to_55_ = 0;
    uint32_t reads_to_55_ = 0;
    bool valid_clear_mode_ = false;
    bool raw_ = false;
    uint8_t raw_info_ = 0;
    uint8_t raw_pt_[35] = {0};
    uint16_t fail_reg_ = 0;
    int fail_count_ = 0;
    bool sleep_out_ = false;
    bool finger_down_ = false;
    bool with_coord_ = false;
    bool report_valid_ = false;
    bool pending_down_ = false;    // finger pressed while an older report was unread
    bool pending_release_ = false; // finger lifted while an older report was unread
    int x_ = 0, y_ = 0;
    int pend_x_ = 0, pend_y_ = 0;
    uint32_t now_ms_ = 0;
    size_t last_point_read_len_ = 0;
    uint32_t short_reads_ = 0;
    uint32_t full_reads_ = 0;
    std::vector<std::string> log_;
};

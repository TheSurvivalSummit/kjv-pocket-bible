#ifdef ARDUINO
#include "update_esp32.h"
#include "../core/firmware_update.h"
#include "../ui/gfx.h"
#include "../fonts/aa_fonts.h"
#include <Arduino.h>
#include <SD_MMC.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <cstdio>

namespace {

void screen(Esp32HAL& hal, const char* title, int percent, const char* detail, bool error) {
    uint16_t* fb = hal.framebuffer();
    if (!fb) return;
    Gfx g(fb, hal.width(), hal.height());
    const int W = g.width(), H = g.height();
    g.clear(0xF7BE);
    const uint16_t ink = 0x2924;
    int y = H / 2 - 70;
    auto wrapped = [&](const char* text, const AAFont& font, int lh) {
        std::string input = text ? text : "";
        std::string line;
        size_t pos = 0;
        while (pos < input.size()) {
            size_t sp = input.find(' ', pos);
            if (sp == std::string::npos) sp = input.size();
            std::string word = input.substr(pos, sp - pos);
            pos = sp + 1;
            if (word.empty()) continue;
            std::string next = line.empty() ? word : line + " " + word;
            if (!line.empty() && g.textWidth(font, next.c_str()) > W - 40) {
                g.drawTextCentered(font, {20, y, W - 40, lh}, line.c_str(), ink);
                y += lh;
                line = word;
            } else line = next;
        }
        if (!line.empty()) {
            g.drawTextCentered(font, {20, y, W - 40, lh}, line.c_str(), ink);
            y += lh;
        }
    };
    if (error) g.clear(0xFFFF);
    wrapped(title, font_ui_lg, 34);
    if (percent >= 0) {
        y += 16;
        g.fillRoundRect(30, y, W - 60, 24, 8, 0xD6B6);
        int fill = (W - 60) * percent / 100;
        if (fill > 0) g.fillRect(30, y + 3, fill, 18, 0x7B42);
        y += 36;
        char num[12];
        std::snprintf(num, sizeof(num), "%d%%", percent);
        std::string p = num;
        wrapped(p.c_str(), font_ui_md, 28);
    }
    if (detail && *detail) {
        y += 12;
        wrapped(detail, font_ui_md, 28);
    }
    hal.flush();
    hal.setBrightness(80);
}

class EspUpdateHost : public fwupdate::Host {
public:
    explicit EspUpdateHost(Esp32HAL& hal) : hal_(hal) {}

    bool begin(size_t size) override {
        const esp_partition_t* running = esp_ota_get_running_partition();
        part_ = esp_ota_get_next_update_partition(running);
        if (!part_ || !running || part_->address == running->address || size > part_->size) return false;
        Serial.printf("[KJV] update: writing %u bytes to %s\n", (unsigned)size, part_->label);
        return esp_ota_begin(part_, size, &handle_) == ESP_OK;
    }
    bool write(const uint8_t* data, size_t len) override {
        return esp_ota_write(handle_, data, len) == ESP_OK;
    }
    bool finish() override { return esp_ota_end(handle_) == ESP_OK; }
    void abort() override { esp_ota_abort(handle_); }
    bool readFlash(size_t offset, uint8_t* dst, size_t len) override {
        return part_ && esp_partition_read(part_, offset, dst, len) == ESP_OK;
    }
    bool activate() override { return part_ && esp_ota_set_boot_partition(part_) == ESP_OK; }
    bool replaceFile(const char* from, const char* to) override {
        fs::FS& card = Esp32HAL::activeSD();
        if (!card.exists(from)) return false;
        if (card.exists(to) && !card.remove(to)) return false;
        return card.rename(from, to);
    }
    void progress(const char* stage, int percent) override {
        screen(hal_, stage, percent, nullptr, false);
    }
private:
    Esp32HAL& hal_;
    const esp_partition_t* part_ = nullptr;
    esp_ota_handle_t handle_ = 0;
};

} // namespace

void checkSdFirmwareUpdate(Esp32HAL& hal) {
    if (!hal.sdReady() || !hal.fileExists(fwupdate::kUpdatePath)) return;
    EspUpdateHost host(hal);
    fwupdate::Outcome out = fwupdate::run(hal, host);
    Serial.printf("[KJV] update: %s\n", out.message.c_str());
    if (out.result == fwupdate::Result::Installed) {
        delay(700);
        ESP.restart();
        for (;;) delay(1000);
    }
    if (out.result == fwupdate::Result::Rejected || out.result == fwupdate::Result::Failed) {
        const char* where = hal.fileExists(fwupdate::kUpdatePath)
            ? "Current firmware kept. Remove /kjv-update.bin to stop this message."
            : "Current firmware kept. File renamed to /kjv-update.rejected.";
        std::string detail = out.message + " " + where;
        screen(hal, "Update not installed", -1, detail.c_str(), true);
        // Continue on tap or BOOT, or automatically after 8 seconds.
        delay(300);
        uint32_t start = millis();
        while (millis() - start < 8000) {
            TouchEvent te = hal.pollTouch();
            if (te.down || hal.isHomeButtonPressed()) break;
            delay(20);
        }
    }
}
#endif

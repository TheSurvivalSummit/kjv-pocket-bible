#ifdef ARDUINO
#include <Arduino.h>
#include <Wire.h>
#include <esp_system.h>
#include <esp_chip_info.h>
#include "platform/hal_esp32.h"
#include <string>
#include "ui/gfx.h"
#include "fonts/aa_fonts.h"

static Esp32HAL g_hal;

static const char* resetName(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON: return "power-on";
        case ESP_RST_EXT: return "external";
        case ESP_RST_SW: return "software";
        case ESP_RST_PANIC: return "PANIC";
        case ESP_RST_INT_WDT: return "int watchdog";
        case ESP_RST_TASK_WDT: return "task watchdog";
        case ESP_RST_WDT: return "watchdog";
        case ESP_RST_BROWNOUT: return "brownout";
        case ESP_RST_DEEPSLEEP: return "deep sleep";
        default: return "other";
    }
}

static bool probe(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

static bool readReg16(uint8_t addr, uint16_t reg, uint8_t* buf, size_t len) {
    memset(buf, 0, len);
    Wire.beginTransmission(addr);
    Wire.write((uint8_t)(reg >> 8));
    Wire.write((uint8_t)(reg & 0xFF));
    if (Wire.endTransmission(false) != 0) return false;
    size_t got = Wire.requestFrom((uint16_t)addr, len);
    for (size_t i = 0; i < len && Wire.available(); ++i) buf[i] = Wire.read();
    return got == len;
}

static bool readReg8(uint8_t addr, uint8_t reg, uint8_t* buf, size_t len) {
    memset(buf, 0, len);
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    size_t got = Wire.requestFrom((uint16_t)addr, len);
    for (size_t i = 0; i < len && Wire.available(); ++i) buf[i] = Wire.read();
    return got == len;
}

static char g_scan[96];
static char g_alt[80];
static uint32_t g_int_toggles = 0;
static int g_int_last = -1;
static uint32_t g_heartbeat = 0;

static void scanBus() {
    g_scan[0] = 0;
    int n = 0;
    for (uint8_t a = 1; a < 127; ++a) {
        if (probe(a)) {
            char tmp[8];
            snprintf(tmp, sizeof(tmp), "%s%02X", n ? " " : "", a);
            if (strlen(g_scan) + strlen(tmp) + 1 < sizeof(g_scan)) strcat(g_scan, tmp);
            ++n;
        }
    }
    if (n == 0) strcpy(g_scan, "none");

    const uint8_t alts[] = {0x38, 0x55, 0x5D, 0x14, 0x15, 0x1A};
    g_alt[0] = 0;
    for (uint8_t a : alts) {
        char tmp[16];
        snprintf(tmp, sizeof(tmp), "%02X:%s ", a, probe(a) ? "yes" : "no");
        strcat(g_alt, tmp);
    }
}

static void sampleInt() {
    int v = digitalRead(PIN_TOUCH_INT);
    if (g_int_last >= 0 && v != g_int_last) ++g_int_toggles;
    g_int_last = v;
}

static void readTouch(char* line, size_t n, char* raw, size_t rn) {
    snprintf(line, n, "Touch: none");
    snprintf(raw, rn, "raw: --");
    if (probe(0x55)) {
        // Same detection as the main firmware: read all 5 points (35 bytes).
        uint8_t info = 0, buf[35] = {0};
        bool ok = readReg16(0x55, 0x0010, &info, 1);
        bool got = readReg16(0x55, 0x0014, buf, sizeof(buf));
        St77922Point d = decodeSt77922((ok && got) ? info : 0, buf, 5, PANEL_W, PANEL_H);
        const uint8_t* pt = buf + d.index * 7;
        int x = ((pt[0] & 0x3F) << 8) | pt[1];
        int y = ((pt[2] & 0x3F) << 8) | pt[3];
        snprintf(line, n, "ST77922 %s x=%d y=%d valid=%d", d.pressed ? "PRESSED" : "up", x, y,
                 (pt[0] & 0x80) ? 1 : 0);
        snprintf(raw, rn, "raw: info=%02X valid=%d pt=%02X %02X %02X %02X %02X %02X %02X",
                 info, (pt[0] & 0x80) ? 1 : 0, pt[0], pt[1], pt[2], pt[3], pt[4], pt[5], pt[6]);
        return;
    }
    if (probe(0x38)) {
        uint8_t d[5] = {0};
        bool ok = readReg8(0x38, 0x02, d, 5);
        int x = ((d[1] & 0x0F) << 8) | d[2];
        int y = ((d[3] & 0x0F) << 8) | d[4];
        bool down = ok && (d[0] & 0x0F);
        snprintf(line, n, "FT 0x38 %s x=%d y=%d", down ? "DOWN" : "up", x, y);
        snprintf(raw, rn, "raw: %02X %02X %02X %02X %02X", d[0], d[1], d[2], d[3], d[4]);
        return;
    }
    uint8_t gt = probe(0x5D) ? 0x5D : (probe(0x14) ? 0x14 : 0);
    if (gt) {
        uint8_t st = 0, pt[4] = {0};
        readReg16(gt, 0x814E, &st, 1);
        readReg16(gt, 0x8150, pt, 4);
        int x = pt[0] | (pt[1] << 8);
        int y = pt[2] | (pt[3] << 8);
        bool down = (st & 0x80) && (st & 0x0F);
        snprintf(line, n, "GT911 0x%02X %s x=%d y=%d", gt, down ? "DOWN" : "up", x, y);
        snprintf(raw, rn, "raw: st=%02X pt=%02X %02X %02X %02X", st, pt[0], pt[1], pt[2], pt[3]);
        if (st & 0x80) {
            Wire.beginTransmission(gt);
            Wire.write((uint8_t)0x81);
            Wire.write((uint8_t)0x4E);
            Wire.write((uint8_t)0);
            Wire.endTransmission();
        }
    }
}

static void drawScreen() {
    uint16_t* fb = g_hal.framebuffer();
    if (!fb) return;
    Gfx g(fb, 320, 480);
    const uint16_t bg = 0x0000, fg = 0xFFFF, acc = 0xFFE0, dim = 0x07FF, green = 0x07E0;
    g.clear(bg);
    int y = 6;
    char line[128];
    auto row = [&](const char* s, uint16_t c) {
        const AAFont* f = &font_ui_sm;
        if (g.textWidth(*f, s) > 304) f = &font_sup_sm;
        g.drawText(*f, 8, y, s, c, 304);
        y += 19;
    };
    g.drawText(font_ui_lg, 8, y, "KJV SD DIAGNOSTIC", acc);
    y += 31;
    snprintf(line, sizeof(line), "Reset: %s  PSRAM %u MB", resetName(esp_reset_reason()),
             (unsigned)(ESP.getPsramSize() / (1024 * 1024)));
    row(line, fg);
    char touch[80], raw[96];
    readTouch(touch, sizeof(touch), raw, sizeof(raw));
    row(touch, acc);
    row(raw, fg);
    snprintf(line, sizeof(line), "SD: %s", g_hal.sdStatus());
    row(line, g_hal.sdReady() ? green : acc);
    snprintf(line, sizeof(line), "%s  %lu MB  FS: %s", g_hal.sdCardType(),
             (unsigned long)g_hal.sdCardMB(), g_hal.sdFilesystem());
    row(line, fg);
    snprintf(line, sizeof(line), "Using: %s", g_hal.sdReady() ? g_hal.sdMode() : "none");
    row(line, fg);
    row(g_hal.boot_sd_ok_ ? "Mounted after boot screen; kept open" : "Boot mount failed", dim);
    row("Boot DMA free bytes: before SD / after SD / after strip", dim);
    {
        char dma[100];
        std::string dm = g_hal.bootDmaShort();
        size_t colon = dm.find(": ");
        snprintf(dma, sizeof(dma), "%s", colon == std::string::npos ? dm.c_str() : dm.c_str() + colon + 2);
        row(dma, dim);
    }
    row("Free / largest free block:", dim);
    for (int i = 0; i < 3; ++i) row(g_hal.heapLine(i).c_str(), dim);

    for (const auto& item : g_hal.sdAttempts()) {
        std::string t = item;
        auto replace = [&](const char* from, const char* to) {
            size_t pos = t.find(from);
            if (pos != std::string::npos) t.replace(pos, strlen(from), to);
        };
        replace("ESP_ERR_TIMEOUT", "timeout");
        replace("ESP_ERR_INVALID_CRC", "CRC");
        replace("ESP_ERR_INVALID_RESPONSE", "response");
        replace("ESP_ERR_NO_MEM", "no memory");
        replace("ESP_ERR_INVALID_STATE", "state");
        replace("ESP_FAIL", "filesystem");
        replace("ESP_", "");
        row(t.c_str(), t.find(": OK") != std::string::npos ? green : fg);
    }
    const auto files = g_hal.sdFileReport();
    // Show the main folder files when space remains above the heartbeat.
    if (files.size() == 4) {
        for (int i = 0; i < 2; ++i) {
            if (y <= 415) row(files[i].c_str(), fg);
        }
    } else if (y <= 415) {
        row("/kjv: files not read", fg);
    }

    g.fillRect(0, 436, 320, 44, bg);
    snprintf(line, sizeof(line), "Heartbeat %lu", (unsigned long)g_heartbeat);
    g.drawText(font_ui_md, 8, 436, line, acc);
    g.drawText(font_sup_sm, 8, 461, "Power-cycle to repeat all SD tests", dim);
    g_hal.flush();

    Serial.printf("[DIAG] hb=%lu scan=[%s] INT=%d toggles=%lu %s %s SD=%s card=%s %luMB fs=%s mode=%s heap=%u\n",
                  (unsigned long)g_heartbeat, g_scan, digitalRead(PIN_TOUCH_INT),
                  (unsigned long)g_int_toggles, touch, raw, g_hal.sdStatus(),
                  g_hal.sdCardType(), (unsigned long)g_hal.sdCardMB(), g_hal.sdFilesystem(),
                  g_hal.sdMode(), (unsigned)ESP.getFreeHeap());
}

void setup() {
    pinMode(PIN_AMP_SHDN, OUTPUT);
    digitalWrite(PIN_AMP_SHDN, HIGH);
    g_hal.begin();
    Serial.setTxTimeoutMs(0);
    Wire.setTimeOut(20);
    pinMode(PIN_TOUCH_INT, INPUT);
    scanBus();
    Serial.println("[DIAG] ==== KJV diagnostic ====");
    Serial.printf("[DIAG] chip rev %d flash %u PSRAM %u reset %d (%s)\n",
                  (int)ESP.getChipRevision(), (unsigned)ESP.getFlashChipSize(),
                  (unsigned)ESP.getPsramSize(), (int)esp_reset_reason(), resetName(esp_reset_reason()));
    g_hal.setBrightness(80);
    drawScreen();
}

void loop() {
    ++g_heartbeat;
    sampleInt();
    if ((g_heartbeat % 4) == 0) scanBus();
    drawScreen();
    if ((g_heartbeat % 20) == 0) {
        Serial.printf("[DIAG] %s | %s | %s\n", g_hal.heapLine(0).c_str(),
                      g_hal.heapLine(1).c_str(), g_hal.heapLine(2).c_str());
    }
    delay(150);
}
#endif

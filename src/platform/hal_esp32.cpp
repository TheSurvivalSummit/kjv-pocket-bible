#ifdef ARDUINO
#include "hal_esp32.h"
#include "../core/crash_streak.h"
#include "../ui/gfx.h"
#include "../fonts/aa_fonts.h"
#include <esp_attr.h>
#include <algorithm>
#include "touch_io.h"
#include <Arduino.h>
#include <Wire.h>
#include <SD_MMC.h>
#include <SPI.h>
#include <SD.h>
#include <driver/gpio.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>
#include <soc/gpio_reg.h>
#include <soc/io_mux_reg.h>
#include <driver/sdmmc_host.h>
#include <driver/sdmmc_defs.h>
#include <sdmmc_cmd.h>
#include <esp_vfs_fat.h>
#include <vector>
#include <cstdlib>
#include <esp_heap_caps.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <cstring>
#include <ctime>

namespace {

struct PanelCmd {
    uint8_t cmd;
    const uint8_t* data;
    uint8_t len;
    uint16_t delay_ms;
};

// Sitronix ST77922 3.5" 320x480 IPS QSPI panel initialization register table
static const uint8_t d_f1[] = {0x00};
static const uint8_t d_60[] = {0x00, 0x00, 0x00};
static const uint8_t d_65[] = {0x80};
static const uint8_t d_79[] = {0x06};
static const uint8_t d_7b1[]= {0x00, 0x08, 0x08};
static const uint8_t d_80[] = {0x55, 0x62, 0x2F, 0x17, 0xF0, 0x52, 0x70, 0xD2, 0x52, 0x62, 0xEA};
static const uint8_t d_81[] = {0x26, 0x52, 0x72, 0x27};
static const uint8_t d_84[] = {0x92, 0x25};
static const uint8_t d_87[] = {0x10, 0x10, 0x58, 0x00, 0x02, 0x3A};
static const uint8_t d_88[] = {0x00, 0x00, 0x2C, 0x10, 0x04, 0x00, 0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x06};
static const uint8_t d_89[] = {0x00, 0x00, 0x00};
static const uint8_t d_8a[] = {0x13, 0x00, 0x2C, 0x00, 0x00, 0x2C, 0x10, 0x10, 0x00, 0x3E, 0x19};
static const uint8_t d_8b[] = {0x15, 0xB1, 0xB1, 0x44, 0x96, 0x2C, 0x10, 0x97, 0x8E};
static const uint8_t d_8c[] = {0x1D, 0xB1, 0xB1, 0x44, 0x96, 0x2C, 0x10, 0x50, 0x0F, 0x01, 0xC5, 0x12, 0x09};
static const uint8_t d_8d[] = {0x0C};
static const uint8_t d_8e[] = {0x33, 0x01, 0x0C, 0x13, 0x01, 0x01};
static const uint8_t d_b3[] = {0x00, 0x30};
static const uint8_t d_71[] = {0xD0};
static const uint8_t d_66[] = {0x02, 0x3F};
static const uint8_t d_be[] = {0x26, 0x00, 0x9D};
static const uint8_t d_70[] = {0x01, 0xA0, 0x11, 0x40, 0xE0, 0x00, 0x11, 0x69, 0x11, 0x00, 0x00, 0x1A};
static const uint8_t d_90[] = {0x04, 0x04, 0x55, 0x74, 0x00, 0x40, 0x43, 0x27, 0x27};
static const uint8_t d_91[] = {0x04, 0x04, 0x55, 0x75, 0x00, 0x40, 0x42, 0x27, 0x27};
static const uint8_t d_92[] = {0x04, 0x44, 0x55, 0xC0, 0x06, 0x00, 0x07, 0x05, 0x90, 0x27};
static const uint8_t d_93[] = {0x04, 0x43, 0x11, 0x00, 0x00, 0x00, 0x00, 0x05, 0x90, 0x27};
static const uint8_t d_94[] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
static const uint8_t d_95[] = {0x96, 0x16, 0x00, 0x00, 0xFF};
static const uint8_t d_96[] = {0x44, 0x53, 0x03, 0x12, 0x23, 0x24, 0x06, 0x05, 0x94, 0x27, 0x00, 0x44};
static const uint8_t d_97[] = {0x44, 0x53, 0x47, 0x56, 0x20, 0x20, 0x02, 0x01, 0x94, 0x27, 0x00, 0x44};
static const uint8_t d_ba[] = {0x55, 0x94, 0x2D, 0x94, 0x27};
static const uint8_t d_9a[] = {0x40, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00};
static const uint8_t d_9b[] = {0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00};
static const uint8_t d_9c[] = {0x5C, 0x12, 0x00, 0x00, 0x10, 0x12, 0x00, 0x00, 0x10, 0x02, 0x00, 0x00, 0x00};
static const uint8_t d_9d[] = {0x8A, 0x51, 0x00, 0x00, 0x00, 0x80, 0x1E, 0x01};
static const uint8_t d_9e[] = {0x51, 0x00, 0x00, 0x00, 0x80, 0x1E, 0x01};
static const uint8_t d_b4[] = {0x1D, 0x1C, 0x1E, 0x0B, 0x14, 0x02, 0x13, 0x09, 0x1E, 0x00, 0x1E, 0x10};
static const uint8_t d_b5[] = {0x1D, 0x1C, 0x1E, 0x0A, 0x15, 0x03, 0x11, 0x08, 0x1E, 0x01, 0x1E, 0x12};
static const uint8_t d_b6[] = {0x77, 0x77, 0x00, 0x0A, 0xFF, 0x0A, 0xFF};
static const uint8_t d_86[] = {0xCD, 0x04, 0xB1, 0x02, 0x58, 0x12, 0x58, 0x0C, 0x13, 0x01, 0xA5, 0x00, 0xA5, 0xA5};
static const uint8_t d_b7[] = {0x07, 0x0A, 0x0E, 0x06, 0x05, 0x03, 0x2B, 0x03, 0x03, 0x42, 0x07, 0x10, 0x10, 0x2E, 0x3F, 0x0D};
static const uint8_t d_b8[] = {0x07, 0x0A, 0x0D, 0x05, 0x05, 0x02, 0x2B, 0x02, 0x03, 0x42, 0x06, 0x10, 0x0F, 0x2E, 0x3F, 0x0D};
static const uint8_t d_b9[] = {0x23, 0x23};
static const uint8_t d_bf1[]= {0x10, 0x14, 0x14, 0x0B, 0x0B, 0x0B};
static const uint8_t d_f2[] = {0x00};
static const uint8_t d_73[] = {0x04, 0xDA, 0x12, 0x54, 0x47};
static const uint8_t d_77[] = {0x6B, 0x5B, 0xFD, 0xC3, 0xC5};
static const uint8_t d_7a[] = {0x15, 0x27};
static const uint8_t d_7b2[]= {0x04, 0x57};
static const uint8_t d_7e[] = {0x01, 0x0E};
static const uint8_t d_bf2[]= {0x36};
static const uint8_t d_e3[] = {0x40, 0x40};
static const uint8_t d_f0[] = {0x00};
static const uint8_t d_d0[] = {0x00};
static const uint8_t d_2a[] = {0x00, 0x00, 0x01, 0x3F};
static const uint8_t d_2b[] = {0x00, 0x00, 0x01, 0xDF};
static const uint8_t d_3a[] = {0x01}; // RGB565
static const uint8_t d_36[] = {0x00}; // Portrait MADCTL
static const uint8_t d_35[] = {0x01}; // TE on

static const PanelCmd ST77922_INIT[] = {
    {0xF1, d_f1, sizeof(d_f1), 0}, {0x60, d_60, sizeof(d_60), 0}, {0x65, d_65, sizeof(d_65), 0},
    {0x79, d_79, sizeof(d_79), 0}, {0x7B, d_7b1,sizeof(d_7b1),0}, {0x80, d_80, sizeof(d_80), 0},
    {0x81, d_81, sizeof(d_81), 0}, {0x84, d_84, sizeof(d_84), 0}, {0x87, d_87, sizeof(d_87), 0},
    {0x88, d_88, sizeof(d_88), 0}, {0x89, d_89, sizeof(d_89), 0}, {0x8A, d_8a, sizeof(d_8a), 0},
    {0x8B, d_8b, sizeof(d_8b), 0}, {0x8C, d_8c, sizeof(d_8c), 0}, {0x8D, d_8d, sizeof(d_8d), 0},
    {0x8E, d_8e, sizeof(d_8e), 0}, {0xB3, d_b3, sizeof(d_b3), 0}, {0xF1, d_f1, sizeof(d_f1), 0},
    {0x71, d_71, sizeof(d_71), 0}, {0x66, d_66, sizeof(d_66), 0}, {0xBE, d_be, sizeof(d_be), 0},
    {0x70, d_70, sizeof(d_70), 0}, {0x90, d_90, sizeof(d_90), 0}, {0x91, d_91, sizeof(d_91), 0},
    {0x92, d_92, sizeof(d_92), 0}, {0x93, d_93, sizeof(d_93), 0}, {0x94, d_94, sizeof(d_94), 0},
    {0x95, d_95, sizeof(d_95), 0}, {0x96, d_96, sizeof(d_96), 0}, {0x97, d_97, sizeof(d_97), 0},
    {0xBA, d_ba, sizeof(d_ba), 0}, {0x9A, d_9a, sizeof(d_9a), 0}, {0x9B, d_9b, sizeof(d_9b), 0},
    {0x9C, d_9c, sizeof(d_9c), 0}, {0x9D, d_9d, sizeof(d_9d), 0}, {0x9E, d_9e, sizeof(d_9e), 0},
    {0xB4, d_b4, sizeof(d_b4), 0}, {0xB5, d_b5, sizeof(d_b5), 0}, {0xB6, d_b6, sizeof(d_b6), 0},
    {0x86, d_86, sizeof(d_86), 0}, {0xB7, d_b7, sizeof(d_b7), 0}, {0xB8, d_b8, sizeof(d_b8), 0},
    {0xB9, d_b9, sizeof(d_b9), 0}, {0xBF, d_bf1,sizeof(d_bf1),0}, {0xF2, d_f2, sizeof(d_f2), 0},
    {0x73, d_73, sizeof(d_73), 0}, {0x77, d_77, sizeof(d_77), 0}, {0x7A, d_7a, sizeof(d_7a), 0},
    {0x7B, d_7b2,sizeof(d_7b2),0}, {0x7E, d_7e, sizeof(d_7e), 0}, {0xBF, d_bf2,sizeof(d_bf2),0},
    {0xE3, d_e3, sizeof(d_e3), 0}, {0xF0, d_f0, sizeof(d_f0), 0}, {0xD0, d_d0, sizeof(d_d0), 0},
    {0x2A, d_2a, sizeof(d_2a), 0}, {0x2B, d_2b, sizeof(d_2b), 0},
    {0x21, nullptr, 0, 0},         // Inversion on
    {0x11, nullptr, 0, 120},       // Sleep out
    {0x29, nullptr, 0, 0},         // Display on
    {0x2C, nullptr, 0, 0},         // Memory write (Freenove init table)
    {0x3A, d_3a, sizeof(d_3a), 0},
    {0x36, d_36, sizeof(d_36), 0},
    {0x35, d_35, sizeof(d_35), 20},
};

static constexpr int STRIP_ROWS = 24;
// Rows per QSPI transaction the bus is initialised for before the SD mount.
static constexpr size_t kBusRowsBeforeSD = 2;
static constexpr size_t STRIP_PIXELS = PANEL_W * STRIP_ROWS;

} // namespace

static const char* resetReasonName(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON: return "power-on";
        case ESP_RST_EXT: return "external reset";
        case ESP_RST_SW: return "software restart";
        case ESP_RST_PANIC: return "PANIC / exception";
        case ESP_RST_INT_WDT: return "interrupt watchdog";
        case ESP_RST_TASK_WDT: return "task watchdog";
        case ESP_RST_WDT: return "other watchdog";
        case ESP_RST_BROWNOUT: return "BROWNOUT";
        case ESP_RST_DEEPSLEEP: return "deep sleep wake";
        default: return "unknown";
    }
}

bool Esp32HAL::begin() {
    // Release any deep-sleep GPIO holds from a previous Power Off.
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis((gpio_num_t)PIN_LCD_BL);
    gpio_hold_dis((gpio_num_t)PIN_AMP_SHDN);
    gpio_hold_dis((gpio_num_t)PIN_RGB_LED);
    gpio_hold_dis((gpio_num_t)PIN_TOUCH_RST);

    // 1. ABSOLUTE SILENCE FIRST: keep the FM8002E speaker amp shut down.
    pinMode(PIN_AMP_SHDN, OUTPUT);
    digitalWrite(PIN_AMP_SHDN, HIGH);
    pinMode(PIN_RGB_LED, OUTPUT);
    digitalWrite(PIN_RGB_LED, LOW);
    pinMode(PIN_KEY_BOOT, INPUT_PULLUP);
    pinMode(PIN_BAT_ADC, INPUT);

    Serial.begin(115200);
    if (reset_text_.empty()) reset_text_ = std::string("Last reset: ") + resetReasonName(esp_reset_reason());
    Serial.setTxTimeoutMs(0);  // never block the UI if the USB host is not reading
    delay(50);
    esp_reset_reason_t rr = esp_reset_reason();
    Serial.println();
    Serial.println("[KJV] ==== KJV Pocket Bible boot ====");
    Serial.printf("[KJV] reset reason: %d (%s)%s\n", (int)rr, resetReasonName(rr),
                  (rr == ESP_RST_PANIC || rr == ESP_RST_TASK_WDT || rr == ESP_RST_INT_WDT ||
                   rr == ESP_RST_WDT || rr == ESP_RST_BROWNOUT) ? "  <-- previous run crashed" : "");
    Serial.printf("[KJV] chip rev %d, flash %u KB\n", (int)ESP.getChipRevision(),
                  (unsigned)(ESP.getFlashChipSize() / 1024));
    Serial.printf("[KJV] heap internal free %u, largest %u\n",
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    Serial.printf("[KJV] PSRAM size %u, free %u\n", (unsigned)ESP.getPsramSize(),
                  (unsigned)ESP.getFreePsram());
    if (ESP.getPsramSize() == 0) {
        Serial.println("[KJV] WARNING: PSRAM not detected; using internal RAM fallbacks");
    }

    // 2. Backlight PWM ready, kept off until the boot screen is drawn.
    ledcSetup(0, 5000, 8);
    ledcAttachPin(PIN_LCD_BL, 0);
    ledcWrite(0, 0);

    // 3-5. Shared boot order (touch_io.h): display buffers, display, boot screen with
    //    the backlight on, THEN SD, THEN touch. The ST77922 is a single TDDI chip: its
    //    touch side does not answer on I2C until the display init sends Sleep Out (0x11).
    //    Freenove's Sketch_11.1_Touch calls tft Init() and draws a frame before
    //    touch_st77922.init(). In v1.1.1 touch was probed before the display, got no
    //    ACK, and stayed disabled. Mounting SD after the display means a slow or stuck
    //    card shows "Starting..." instead of a black screen.
    bool buffers_ok = true;
    runHardwareBoot([&](BootStep step) {
        switch (step) {
            case BootStep::MountSD:
                startHangWatch();  // watch the SD mount and everything after it
                boot_dma_before_sd_ = heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
                Serial.printf("[KJV] internal DMA free before SD mount: %u bytes\n", boot_dma_before_sd_);
                boot_sd_ok_ = mountSD();  // kept mounted afterwards
                boot_dma_after_sd_ = heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
                Serial.printf("[KJV] internal DMA free after SD mount: %u bytes\n", boot_dma_after_sd_);
                break;
            case BootStep::DisplayBuffers:
                allocateDisplayBuffers(true);  // PSRAM framebuffer + minimal 2-row DMA strip
                if (!fb_) {
                    Serial.println("[KJV] FATAL: framebuffer allocation failed");
                    buffers_ok = false;
                }
                break;
            case BootStep::Display:
                initDisplay();
                showBootScreen();  // visible before SD and touch init
                break;
            case BootStep::DisplayStrip:
                growDisplayStrip();  // full strip only after SD has first claim on internal DMA
                boot_dma_after_strip_ = heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
                Serial.printf("[KJV] internal DMA free after QSPI strip allocation: %u bytes\n", boot_dma_after_strip_);
                break;
            case BootStep::Touch:
                touch_.beginAfterDisplay();
                break;
        }
    });
    if (!buffers_ok) return false;
    Serial.printf("[KJV] SD: %s\n", sd_status_);
    Serial.printf("[KJV] boot done, heap free %u, PSRAM free %u\n",
                  (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
    Serial.printf("[KJV] %s\n", memoryReport().c_str());
    return displayReady();
}

void Esp32HAL::allocateDisplayBuffers(bool minimal) {
    const size_t fb_bytes = (size_t)PANEL_W * PANEL_H * sizeof(uint16_t);
    if (!fb_) fb_ = (uint16_t*)heap_caps_calloc(1, fb_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    Serial.printf("[KJV] framebuffer %p (%u bytes, PSRAM)\n", (void*)fb_, (unsigned)fb_bytes);

    // 12 rows = 7680 bytes. Before the SD mount use only 2 rows = 1280 bytes.
    const size_t tries[] = {12, 8, 6, 2};
    if (!dma_buf_) {
        if (minimal) {
            dma_buf_ = (uint16_t*)heap_caps_malloc(PANEL_W * 2 * sizeof(uint16_t),
                                                   MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
            if (dma_buf_) strip_rows_ = 2;
        } else {
            for (size_t t : tries) {
                dma_buf_ = (uint16_t*)heap_caps_malloc(PANEL_W * t * sizeof(uint16_t),
                                                       MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
                if (dma_buf_) { strip_rows_ = t; break; }
            }
        }
    }
    Serial.printf("[KJV] QSPI DMA strip %p, %u rows\n", (void*)dma_buf_, (unsigned)strip_rows_);
}

void Esp32HAL::initDisplay() {
    spi_bus_config_t buscfg{};
    buscfg.data0_io_num = PIN_LCD_D0;
    buscfg.data1_io_num = PIN_LCD_D1;
    buscfg.sclk_io_num  = PIN_LCD_SCLK;
    buscfg.data2_io_num = PIN_LCD_D2;
    buscfg.data3_io_num = PIN_LCD_D3;
    // The QSPI bus is brought up BEFORE the SD mount (1.1.6+), and on the ESP32-S3 the
    // bus DMA descriptors live in internal DMA RAM, sized by max_transfer_sz. Reserve
    // only the minimal 2-row transfer here; flushLocked never sends more than
    // bus_rows_limit_ rows per transaction, so this stays valid for the whole run.
    buscfg.max_transfer_sz = PANEL_W * kBusRowsBeforeSD * 2 + 64;
    buscfg.flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_QUAD;
    esp_err_t e1 = spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO);

    // Same device setup as Freenove's ST77922 driver: the SPI peripheral drives CS.
    spi_device_interface_config_t devcfg{};
    devcfg.command_bits = 0;
    devcfg.address_bits = 0;
    devcfg.mode = 0;
    devcfg.clock_speed_hz = 80000000;
    devcfg.spics_io_num = PIN_LCD_CS;
    devcfg.queue_size = 4;
    devcfg.flags = SPI_DEVICE_HALFDUPLEX;
    esp_err_t e2 = spi_bus_add_device(SPI2_HOST, &devcfg, &qspi_);
    Serial.printf("[KJV] QSPI bus=%s device=%s\n", esp_err_to_name(e1), esp_err_to_name(e2));
    if (e2 != ESP_OK) { qspi_ = nullptr; return; }

    for (const auto& c : ST77922_INIT) {
        qspiWriteCmd(c.cmd, c.data, c.len);
        if (c.delay_ms > 0) delay(c.delay_ms);
    }
    Serial.println("[KJV] ST77922 panel initialised");
}

void Esp32HAL::qspiWriteCmd(uint8_t cmd, const uint8_t* data, size_t len) {
    spi_transaction_ext_t t{};
    t.base.flags = SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR;
    t.base.cmd = 0x02; // 1-wire command write
    t.base.addr = ((uint32_t)cmd) << 8;
    t.command_bits = 8;
    t.address_bits = 24;
    t.base.length = len * 8;
    t.base.tx_buffer = (len > 0) ? data : nullptr;

    if (!qspi_) return;
    spi_device_polling_transmit(qspi_, (spi_transaction_t*)&t);
}

void Esp32HAL::setWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    uint8_t ca[4] = {(uint8_t)(x0 >> 8), (uint8_t)(x0 & 0xFF), (uint8_t)(x1 >> 8), (uint8_t)(x1 & 0xFF)};
    uint8_t ra[4] = {(uint8_t)(y0 >> 8), (uint8_t)(y0 & 0xFF), (uint8_t)(y1 >> 8), (uint8_t)(y1 & 0xFF)};
    qspiWriteCmd(0x2A, ca, 4);
    qspiWriteCmd(0x2B, ra, 4);
}

void Esp32HAL::setLandscape(bool landscape) {
    landscape_ = landscape;
}

// CS stays LOW for the whole frame: the first chunk carries the pixel-write
// opcode (0x32, 0x003C00) and later chunks continue as raw data, exactly as
// Freenove's ST77922::Fill_Colors does.
static esp_err_t txChunk(spi_device_handle_t dev, const uint16_t* data, size_t pixels,
                        bool first, bool keep_cs) {
    spi_transaction_ext_t t{};
    if (first) {
        t.base.flags = SPI_TRANS_MODE_QIO | SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR;
        t.base.cmd = 0x32;
        t.base.addr = 0x3C << 8;
        t.command_bits = 8;
        t.address_bits = 24;
    } else {
        t.base.flags = SPI_TRANS_MODE_QIO | SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR |
                       SPI_TRANS_VARIABLE_DUMMY;
        t.command_bits = 0;
        t.address_bits = 0;
        t.dummy_bits = 0;
    }
    if (keep_cs) t.base.flags |= SPI_TRANS_CS_KEEP_ACTIVE;
    t.base.length = pixels * 16;
    t.base.tx_buffer = data;
    return spi_device_polling_transmit(dev, (spi_transaction_t*)&t);
}

static inline uint16_t swap16(uint16_t c) { return (uint16_t)((c >> 8) | (c << 8)); }

static SemaphoreHandle_t flush_mutex() {
    static SemaphoreHandle_t m = xSemaphoreCreateMutex();
    return m;
}

void Esp32HAL::flush() {
    SemaphoreHandle_t m = flush_mutex();
    if (m) xSemaphoreTake(m, portMAX_DELAY);
    flushLocked();
    if (m) xSemaphoreGive(m);
}

void Esp32HAL::growDisplayStrip() {
    SemaphoreHandle_t m = flush_mutex();
    if (m) xSemaphoreTake(m, portMAX_DELAY);
    // Keep the current strip until a bigger one has actually been allocated, so a
    // failed grow can never leave dma_buf_ null (which would skip every flush and
    // leave the screen dark).
    if (dma_buf_ && strip_rows_ < 12) {
        const size_t tries[] = {12, 8, 6};
        for (size_t t : tries) {
            if (t <= strip_rows_) break;
            uint16_t* bigger = (uint16_t*)heap_caps_malloc(PANEL_W * t * sizeof(uint16_t),
                                                           MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
            if (bigger) {
                heap_caps_free(dma_buf_);
                dma_buf_ = bigger;
                strip_rows_ = t;
                break;
            }
        }
    } else if (!dma_buf_) {
        allocateDisplayBuffers();
    }
    // The SD card has mounted (or failed) by now, so the bus may use larger DMA
    // transfers. Only raise the per-transaction limit if the bus re-init succeeds;
    // otherwise flushes keep using 2-row transactions, which always fit.
    if (strip_rows_ > kBusRowsBeforeSD && bus_rows_limit_ < strip_rows_) {
        if (reinitQspiBus(strip_rows_)) bus_rows_limit_ = strip_rows_;
        else Serial.println("[KJV] QSPI bus re-init failed; keeping 2-row transfers");
    }
    Serial.printf("[KJV] QSPI DMA strip after SD: %p, %u rows, max %u rows per transfer\n",
                  (void*)dma_buf_, (unsigned)strip_rows_, (unsigned)bus_rows_limit_);
    if (m) xSemaphoreGive(m);
}

bool Esp32HAL::reinitQspiBus(size_t rows) {
    // Boot only, after the SD mount. The hang watch is already running by then, but
    // growDisplayStrip() holds flush_mutex, so a hang-screen flush cannot race this re-init.
    if (!qspi_) return false;
    if (spi_bus_remove_device(qspi_) != ESP_OK) return false;
    qspi_ = nullptr;
    spi_bus_free(SPI2_HOST);
    spi_bus_config_t buscfg{};
    buscfg.data0_io_num = PIN_LCD_D0;
    buscfg.data1_io_num = PIN_LCD_D1;
    buscfg.sclk_io_num  = PIN_LCD_SCLK;
    buscfg.data2_io_num = PIN_LCD_D2;
    buscfg.data3_io_num = PIN_LCD_D3;
    buscfg.max_transfer_sz = PANEL_W * rows * 2 + 64;
    buscfg.flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_QUAD;
    esp_err_t e1 = spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO);
    spi_device_interface_config_t devcfg{};
    devcfg.command_bits = 0;
    devcfg.address_bits = 0;
    devcfg.mode = 0;
    devcfg.clock_speed_hz = 80000000;
    devcfg.spics_io_num = PIN_LCD_CS;
    devcfg.queue_size = 4;
    devcfg.flags = SPI_DEVICE_HALFDUPLEX;
    esp_err_t e2 = (e1 == ESP_OK) ? spi_bus_add_device(SPI2_HOST, &devcfg, &qspi_) : e1;
    if (e2 != ESP_OK) {
        qspi_ = nullptr;
        // Fall back to the small bus so the display still works.
        buscfg.max_transfer_sz = PANEL_W * kBusRowsBeforeSD * 2 + 64;
        if (e1 == ESP_OK) spi_bus_free(SPI2_HOST);
        if (spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO) == ESP_OK) {
            if (spi_bus_add_device(SPI2_HOST, &devcfg, &qspi_) != ESP_OK) qspi_ = nullptr;
        }
        Serial.printf("[KJV] QSPI re-init for %u rows failed: %s\n", (unsigned)rows, esp_err_to_name(e2));
        return false;
    }
    Serial.printf("[KJV] QSPI bus re-initialised after SD for %u-row transfers\n", (unsigned)rows);
    return true;
}

void Esp32HAL::flushLocked() {
    if (!displayReady()) {
        if (flush_errors_++ == 0) Serial.println("[KJV] flush skipped: display not ready");
        return;
    }
    setWindow(0, 0, PANEL_W - 1, PANEL_H - 1);
    const size_t total = (size_t)PANEL_W * PANEL_H;
    size_t rows = strip_rows_ ? strip_rows_ : 2;
    if (rows > bus_rows_limit_) rows = bus_rows_limit_;
    const size_t chunk_px = (size_t)PANEL_W * rows;
    ++flush_count_;

    if (spi_device_acquire_bus(qspi_, portMAX_DELAY) != ESP_OK) {
        if (flush_errors_++ == 0) Serial.println("[KJV] flush: could not acquire QSPI bus");
        return;
    }

    size_t done = 0;
    bool first = true;
    while (done < total) {
        size_t n = (total - done > chunk_px) ? chunk_px : (total - done);
        for (size_t i = 0; i < n; ++i) {
            size_t idx = done + i;
            if (landscape_) {
                int py = (int)(idx / PANEL_W), px = (int)(idx % PANEL_W);
                int lx = py;
                int ly = PANEL_W - 1 - px;
                dma_buf_[i] = swap16(fb_[ly * PANEL_H + lx]);
            } else {
                dma_buf_[i] = swap16(fb_[idx]);
            }
        }
        esp_err_t te = txChunk(qspi_, dma_buf_, n, first, done + n < total);
        if (te != ESP_OK) {
            if (flush_errors_++ == 0) {
                Serial.printf("[KJV] flush: QSPI transmit failed: %s\n", esp_err_to_name(te));
            }
            // Abort this frame and raise CS. Save and restore both routing registers
            // so the pin goes back exactly to its previous SPI2 connection.
            {
                const uint32_t mux = REG_READ(IO_MUX_GPIO10_REG);
                const uint32_t sel = REG_READ(GPIO_FUNC10_OUT_SEL_CFG_REG);
                gpio_set_level((gpio_num_t)PIN_LCD_CS, 1);
                esp_rom_gpio_connect_out_signal(PIN_LCD_CS, SIG_GPIO_OUT_IDX, false, false);
                esp_rom_gpio_pad_select_gpio(PIN_LCD_CS);
                delayMicroseconds(2);
                REG_WRITE(GPIO_FUNC10_OUT_SEL_CFG_REG, sel);
                REG_WRITE(IO_MUX_GPIO10_REG, mux);
            }
            display_restored_ = true;  // ask the UI to redraw the aborted frame
            break;
        }
        done += n;
        first = false;
    }
    spi_device_release_bus(qspi_);
}

// Marks a blocking SD call for the hang watch and feeds the loop-alive time on
// entry and exit, so the time spent inside SD I/O does not count as a UI stall
// until it exceeds the longer SD threshold.
struct SdIoGuard {
    Esp32HAL& h;
    explicit SdIoGuard(Esp32HAL& hal) : h(hal) { h.loop_alive_ms_ = ::millis(); h.sd_io_depth_ = h.sd_io_depth_ + 1; }
    ~SdIoGuard() { h.sd_io_depth_ = h.sd_io_depth_ - 1; h.loop_alive_ms_ = ::millis(); }
};

bool Esp32HAL::mountSD() {
    SdIoGuard sd_guard(*this);
    bool ok = mountSDInternal();
    if (ok) {
        heap_recovery_done_ = false;
        return true;
    }
    // Only release display memory when the failure was caused by low memory.
    // Do this once until a mount succeeds, so a missing card does not flicker the screen.
    if (heap_recovery_done_ || !fb_) return false;
    bool no_mem = false;
    for (const auto& a : sdAttempts()) {
        if (a.find("ESP_ERR_NO_MEM") != std::string::npos) no_mem = true;
    }
    if (!no_mem && sdAttempts().size() >= 2) {
        // SPI failures do not include an error code; check available DMA memory as well.
        no_mem = heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL) < 16384;
    }
    if (!no_mem) return false;

    heap_recovery_done_ = true;
    SemaphoreHandle_t m = flush_mutex();
    if (m) xSemaphoreTake(m, portMAX_DELAY);
    Serial.println("[KJV] SD mount low on memory; freeing display buffers and retrying");
    heap_caps_free(fb_); fb_ = nullptr;
    heap_caps_free(dma_buf_); dma_buf_ = nullptr;
    ok = mountSDInternal();
    allocateDisplayBuffers();
    display_restored_ = true;
    if (ok) heap_recovery_done_ = false;
    if (m) xSemaphoreGive(m);
    return ok;
}

// ---------------------------------------------------------------------------
// Backlight / screen-power state machine. This is the ONLY code that writes the
// backlight PWM after setup. The UI sends one request per loop (applyScreenPower);
// boot, hang and fatal screens request On through setBrightness(). Nothing else
// turns the backlight off or on, so no two pieces of code can fight over it.
// ---------------------------------------------------------------------------
uint32_t Esp32HAL::backlightDutyFor(uint8_t pct) const {
    // Gentle perceptual gamma curve so low brightness is truly calm in a dim church
    float norm = pct / 100.0f;
    uint32_t duty = (uint32_t)(8.0f + 247.0f * norm * norm);
    if (duty > 255) duty = 255;
    return duty;
}

void Esp32HAL::driveBacklight(ScreenPower want, uint8_t pct, const char* why) {
    if (pct < 10) pct = 10;     // never blank the screen through the brightness path
    if (pct > 100) pct = 100;
    const bool changed = !power_valid_ || want != power_ || (want != ScreenPower::Sleep && pct != power_pct_);
    if (want != ScreenPower::Sleep) {
        brightness_ = pct;
        power_pct_ = pct;
    }
    power_ = want;
    power_valid_ = true;
    asleep_ = (want == ScreenPower::Sleep);
    const uint32_t duty = asleep_ ? 0 : backlightDutyFor(power_pct_);
    ledcWrite(0, duty);
    if (changed) {
        ++bl_transitions_;
        if (asleep_) ++bl_off_count_;
        Serial.printf("[KJV] backlight -> %s %u%% (%s) t=%lu ms, transitions=%lu\n",
                      asleep_ ? "SLEEP off" : (want == ScreenPower::Dim ? "DIM" : "ON"),
                      asleep_ ? 0u : (unsigned)power_pct_, why ? why : "",
                      (unsigned long)::millis(), (unsigned long)bl_transitions_);
    }
}

void Esp32HAL::applyScreenPower(ScreenPower want, uint8_t pct) {
    driveBacklight(want, pct, want == ScreenPower::Sleep ? "sleep" : (want == ScreenPower::Dim ? "dim" : "awake"));
}

void Esp32HAL::backlightOff() {
    driveBacklight(ScreenPower::Sleep, brightness_, "sleep");
}

void Esp32HAL::setBrightness(uint8_t pct) {
    driveBacklight(ScreenPower::Awake, pct, power_ == ScreenPower::Sleep ? "wake" : "brightness");
}

static uint32_t g_touch_writes = 0;          // GT911 clear writes actually sent
static uint32_t g_touch_writes_blocked = 0;  // attempts blocked because the address was 0x55
// Counters from the previous run, kept in RTC memory so they survive a reset
// (not a power loss). Updated continuously; read once at boot for last_reset.txt.
struct KjvRunCounters {
    uint32_t magic;
    uint32_t i2c_errors;
    uint32_t redetects;
    uint32_t writes;
    uint32_t bl_changes;
    uint32_t bl_offs;
};
static constexpr uint32_t kKjvCountersMagic = 0x4B4A4331;
RTC_NOINIT_ATTR KjvRunCounters g_kjv_run_counters;
static std::string g_prev_run_counters = "Previous run counters: not available (power-on or first boot)";

void kjvCapturePreviousCounters(bool power_on) {
    if (!power_on && g_kjv_run_counters.magic == kKjvCountersMagic) {
        char line[200];
        std::snprintf(line, sizeof(line),
                      "Previous run counters: touch I2C errors %lu, re-detects %lu, writes %lu; backlight changes %lu, sleep-offs %lu",
                      (unsigned long)g_kjv_run_counters.i2c_errors, (unsigned long)g_kjv_run_counters.redetects,
                      (unsigned long)g_kjv_run_counters.writes, (unsigned long)g_kjv_run_counters.bl_changes,
                      (unsigned long)g_kjv_run_counters.bl_offs);
        g_prev_run_counters = line;
    }
    g_kjv_run_counters = KjvRunCounters{kKjvCountersMagic, 0, 0, 0, 0, 0};
}

void Esp32HAL::capturePreviousRunCounters(bool power_on) { kjvCapturePreviousCounters(power_on); }

uint32_t Esp32HAL::touchWrites() const { return g_touch_writes; }

std::string Esp32HAL::touchReport() const {
    char line[140];
    std::snprintf(line, sizeof(line), "Touch I2C: %lu errors, %lu re-detects, %lu writes (%lu blocked)",
                  (unsigned long)touch_.i2cErrors(), (unsigned long)touch_.redetects(),
                  (unsigned long)g_touch_writes, (unsigned long)g_touch_writes_blocked);
    return line;
}

std::string Esp32HAL::backlightReport() const {
    char line[120];
    std::snprintf(line, sizeof(line), "Backlight: %s, %lu changes, %lu sleep-offs",
                  power_ == ScreenPower::Sleep ? "sleep" : (power_ == ScreenPower::Dim ? "dim" : "on"),
                  (unsigned long)bl_transitions_, (unsigned long)bl_off_count_);
    return line;
}

// Arduino Wire implementation of the bus under the shared touch driver.
namespace {
class WireTouchIo : public TouchIo {
public:
    bool probe(uint8_t addr) override {
        Wire.beginTransmission(addr);
        return Wire.endTransmission() == 0;
    }
    bool readReg16(uint8_t addr, uint16_t reg, uint8_t* buf, size_t len) override {
        std::memset(buf, 0, len);
        Wire.beginTransmission(addr);
        Wire.write((uint8_t)(reg >> 8));
        Wire.write((uint8_t)(reg & 0xFF));
        if (Wire.endTransmission(false) != 0) return false;
        size_t got = Wire.requestFrom((uint16_t)addr, len);
        for (size_t i = 0; i < len && Wire.available(); ++i) buf[i] = Wire.read();
        return got == len;
    }
    bool readReg8(uint8_t addr, uint8_t reg, uint8_t* buf, size_t len) override {
        std::memset(buf, 0, len);
        Wire.beginTransmission(addr);
        Wire.write(reg);
        if (Wire.endTransmission(false) != 0) return false;
        size_t got = Wire.requestFrom((uint16_t)addr, len);
        for (size_t i = 0; i < len && Wire.available(); ++i) buf[i] = Wire.read();
        return got == len;
    }
    bool gt911Read(uint8_t addr, uint16_t reg, uint8_t* buf, size_t len) override {
        return readReg16(addr, reg, buf, len);
    }
    void gt911Clear(uint8_t addr) override {
        if (addr == TOUCH_I2C_ADDR) { ++g_touch_writes_blocked; return; }  // never write GT911 registers to the ST77922
        ++g_touch_writes;
        Wire.beginTransmission(addr);
        Wire.write((uint8_t)0x81);
        Wire.write((uint8_t)0x4E);
        Wire.write((uint8_t)0x00);
        Wire.endTransmission();
    }
    void resetTouchController() override {
        pinMode(PIN_TOUCH_RST, OUTPUT);
        pinMode(PIN_TOUCH_INT, INPUT);
        digitalWrite(PIN_TOUCH_RST, HIGH);
        digitalWrite(PIN_TOUCH_RST, LOW);
        delay(100);
        digitalWrite(PIN_TOUCH_RST, HIGH);
        delay(100);
        if (!wire_started_) {
            Wire.begin(PIN_TOUCH_SDA, PIN_TOUCH_SCL);
            Wire.setClock(100000);
            Wire.setTimeOut(20);
            wire_started_ = true;
        }
    }
    void delayMs(uint32_t ms) override { delay(ms); }
    uint32_t millis() override { return ::millis(); }
    int intLevel() override { return digitalRead(PIN_TOUCH_INT); }
    void log(const char* line) override { Serial.println(line); }

private:
    bool wire_started_ = false;
};

WireTouchIo g_touch_io;
}  // namespace

Esp32HAL::Esp32HAL() : touch_(g_touch_io) {}

TouchEvent Esp32HAL::pollTouch() {
    TouchEvent te = touch_.poll(landscape_);
    if (g_kjv_run_counters.magic == kKjvCountersMagic) {
        g_kjv_run_counters.i2c_errors = touch_.i2cErrors();
        g_kjv_run_counters.redetects = touch_.redetects();
        g_kjv_run_counters.writes = g_touch_writes;
        g_kjv_run_counters.bl_changes = bl_transitions_;
        g_kjv_run_counters.bl_offs = bl_off_count_;
    }
    if (te.down && !touch_prev_down_) {
        Serial.printf("[KJV] touch heap=%u psram=%u\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
    }
    touch_prev_down_ = te.down;
    return te;
}

bool Esp32HAL::isHomeButtonPressed() {
    return digitalRead(PIN_KEY_BOOT) == LOW;
}

uint32_t Esp32HAL::millis() const { return ::millis(); }
uint64_t Esp32HAL::micros() const { return (uint64_t)::micros(); }
void Esp32HAL::delayMs(uint32_t ms) { ::delay(ms); }

void Esp32HAL::serviceWatchdog() {
    // Safe before the watchdog is started: resetting an unsubscribed task just fails.
    esp_task_wdt_reset();
    loop_alive_ms_ = ::millis();
    // Yield so the idle task and the hang watch keep running during long work.
    static uint32_t last_yield = 0;
    uint32_t now = ::millis();
    if (now != last_yield) { last_yield = now; vTaskDelay(1); }
}

void Esp32HAL::enterLightSleep() {
    // Do not enter light sleep: panel/touch state after light sleep is
    // unverified on this board, and a failed wake would look like a blank
    // screen. The backlight is off; the loop keeps polling touch and BOOT.
}

void Esp32HAL::enterDeepSleep() {
    Serial.println("[KJV] Power Off: entering deep sleep (press RESET to turn on)");
    backlightOff();
    if (fb_) {
        std::memset(fb_, 0, (size_t)PANEL_W * PANEL_H * sizeof(uint16_t));
        flush();
    }
    // Put ST77922 TDDI (display and integrated touch controller) to sleep.
    SemaphoreHandle_t m = flush_mutex();
    if (m) xSemaphoreTake(m, portMAX_DELAY);
    if (qspi_) {
        qspiWriteCmd(0x28, nullptr, 0); // DISPOFF
        qspiWriteCmd(0x10, nullptr, 0); // SLPIN
    }
    if (m) xSemaphoreGive(m);
    delay(10);

    // Hold power-drawing and audio-mute pins in their safe off state during deep sleep.
    ledcDetachPin(PIN_LCD_BL);
    pinMode(PIN_LCD_BL, OUTPUT);
    digitalWrite(PIN_LCD_BL, LOW);
    gpio_hold_en((gpio_num_t)PIN_LCD_BL);

    pinMode(PIN_AMP_SHDN, OUTPUT);
    digitalWrite(PIN_AMP_SHDN, HIGH); // FM8002E active-high shutdown (silent)
    gpio_hold_en((gpio_num_t)PIN_AMP_SHDN);

    pinMode(PIN_RGB_LED, OUTPUT);
    digitalWrite(PIN_RGB_LED, LOW);
    gpio_hold_en((gpio_num_t)PIN_RGB_LED);

    pinMode(PIN_TOUCH_RST, OUTPUT);
    digitalWrite(PIN_TOUCH_RST, LOW); // hold TDDI touch controller in reset/sleep
    gpio_hold_en((gpio_num_t)PIN_TOUCH_RST);

    gpio_deep_sleep_hold_en();

    Serial.flush();
    // No wake sources: only the hardware RESET (EN) button turns the device back on.
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    esp_deep_sleep_start();
}

int Esp32HAL::batteryPercent() {
    uint32_t mv = analogReadMilliVolts(PIN_BAT_ADC) * 2;
    if (mv < 2500) return -1;
    if (mv >= 4150) return 100;
    if (mv <= 3300) return 0;
    return (int)((mv - 3300) * 100 / (4150 - 3300));
}

int Esp32HAL::dayOfYear() {
    time_t now = ::time(nullptr);
    if (now < 1700000000) return 0; // RTC not set -> deterministic fallback
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    return tm_now.tm_yday + 1;
}

#include "sd_mount.inc"

void Esp32HAL::showBootScreen() {
    if (!displayReady()) return;
    Gfx g(fb_, PANEL_W, PANEL_H);
    const uint16_t bg = 0x18C3, fg = 0xFFFF, dim = 0xBDF7;
    g.clear(bg);
    g.drawTextCentered(font_ui_lg, {12, PANEL_H / 2 - 40, PANEL_W - 24, 36}, APP_BRAND_NAME, fg);
    g.drawTextCentered(font_ui_md, {12, PANEL_H / 2 + 4, PANEL_W - 24, 30}, "Starting...", dim);
    char line[64];
    std::snprintf(line, sizeof(line), "v%s", APP_VERSION);
    g.drawTextCentered(font_ui_sm, {12, PANEL_H - 60, PANEL_W - 24, 24}, line, dim);
    const AAFont& rf = g.textWidth(font_ui_sm, reset_text_.c_str()) > PANEL_W - 24 ? font_sup_sm : font_ui_sm;
    g.drawTextCentered(rf, {12, PANEL_H - 36, PANEL_W - 24, 24}, reset_text_.c_str(), dim);
    flush();
    setBrightness(70);
    boot_screen_ms_ = ::millis();
    Serial.println("[KJV] boot screen shown, backlight on");
}

void Esp32HAL::showFatalScreen(const char* line1, const char* line2) {
    if (!displayReady()) return;
    const uint16_t red = 0xF800, white = 0xFFFF;
    for (int i = 0; i < PANEL_W * PANEL_H; ++i) fb_[i] = red;
    for (int y = 40; y < 60; ++y) for (int x = 40; x < PANEL_W - 40; ++x) fb_[y * PANEL_W + x] = white;
    for (int y = PANEL_H - 60; y < PANEL_H - 40; ++y) for (int x = 40; x < PANEL_W - 40; ++x) fb_[y * PANEL_W + x] = white;
    flush();
    setBrightness(80);
    Serial.printf("[KJV] ERROR SCREEN: %s | %s\n", line1 ? line1 : "", line2 ? line2 : "");
}

bool Esp32HAL::fileExists(const char* path) {
    SdIoGuard sd_guard(*this);
    return sd_ok_ && cardFS().exists(path);
}

size_t Esp32HAL::fileSize(const char* path) {
    SdIoGuard sd_guard(*this);
    if (!sd_ok_) return 0;
    File f = cardFS().open(path, FILE_READ);
    if (!f) return 0;
    size_t sz = f.size();
    f.close();
    return sz;
}

bool Esp32HAL::readFileRange(const char* path, size_t offset, void* dst, size_t len) {
    SdIoGuard sd_guard(*this);
    if (!sd_ok_ || !path) return false;
    auto attempt = [&]() {
        File f = cardFS().open(path, FILE_READ);
        if (!f) return false;
        if (!f.seek(offset)) { f.close(); return false; }
        size_t got = len ? f.read((uint8_t*)dst, len) : 0;
        f.close();
        return got == len;
    };
    if (attempt()) return true;
    bool bible = std::strcmp(path, "/kjv/kjv.bin") == 0 || std::strcmp(path, "/kjv.bin") == 0;
    if (bible && len) {
        delay(10);
        if (attempt()) return true;
        // Check the card header to distinguish a removed card from an individual bad read.
        char hdr[4] = {};
        File f = cardFS().open(path, FILE_READ);
        bool alive = f && f.read((uint8_t*)hdr, 4) == 4 && std::memcmp(hdr, "KJV1", 4) == 0;
        if (f) f.close();
        if (!alive) {
            sd_ok_ = false;
            sd_status_ = "card removed or read failed";
            g_card = CardInfo();
            Serial.println("[KJV] SD read failed; card removed or unreadable");
        }
    }
    return false;
}

bool Esp32HAL::writeFileAtomic(const char* path, const void* src, size_t len) {
    SdIoGuard sd_guard(*this);
    if (!sd_ok_) return false;
    std::string tmp = std::string(path) + ".tmp";
    File f = cardFS().open(tmp.c_str(), FILE_WRITE);
    if (!f) return false;
    size_t wr = f.write((const uint8_t*)src, len);
    f.flush();
    f.close();
    if (wr != len) return false;
    if (cardFS().exists(path)) cardFS().remove(path);
    return cardFS().rename(tmp.c_str(), path);
}

void Esp32HAL::noteLoopAlive() {
    loop_started_ = true;
    loop_alive_ms_ = ::millis();
    esp_task_wdt_reset();
}

static Esp32HAL* g_watch_hal = nullptr;
// Set before a hang-watch restart; read and cleared by main at the next boot.
RTC_NOINIT_ATTR uint32_t g_kjv_hang_restart_flag;

static void hangWatchTask(void*) {
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500));
        if (!g_watch_hal) continue;
        uint32_t last = g_watch_hal->loop_alive_ms_;
        if (last == 0) continue;
        // Normal limit 6 s. While a blocking SD call is running, allow 11 s: a slow
        // or failing card can hold one call for several seconds. The task watchdog
        // (12 s) still resets a call that never returns.
        uint32_t limit = g_watch_hal->sd_io_depth_ ? 11000 : 6000;
        // Before the UI loop has run once, boot (SD mount, data load) may legitimately
        // take longer; the task watchdog is not subscribed yet either.
        if (!g_watch_hal->loop_started_) limit = 30000;
        static uint32_t hang_seen_ms = 0;
        if (::millis() - last > limit) {
            Serial.printf("[KJV] HANG: UI loop stalled for %lu ms\n", (unsigned long)(::millis() - last));
            if (!g_watch_hal->showHangScreen()) {
                // The display is stuck. Do not wait forever: restart and count the hang.
                Serial.println("[KJV] HANG: display busy; restarting");
                kjvMarkHangRestart(g_kjv_hang_restart_flag);
                esp_restart();
            }
            // Give the message a moment, then restart so the device comes back to Home
            // instead of staying frozen if the watchdog itself does not reset it.
            if (hang_seen_ms == 0) hang_seen_ms = ::millis();
            if (::millis() - hang_seen_ms > 3000) {
                Serial.println("[KJV] HANG: restarting");
                Serial.flush();
                // esp_restart() reports a software reset, so leave a flag in RTC
                // memory for the next boot to count this hang as a crash.
                kjvMarkHangRestart(g_kjv_hang_restart_flag);
                esp_restart();
            }
            uint16_t* fb = g_watch_hal->framebuffer();
            if (fb) {
                // showFatalScreen already painted red bars
            }
            vTaskDelay(pdMS_TO_TICKS(2000));
        } else {
            // The loop is alive again: a later stall gets its own 3 s grace.
            hang_seen_ms = 0;
        }
    }
}

const char* Esp32HAL::lastResetText() const { return reset_text_.c_str(); }

bool Esp32HAL::showHangScreen() {
    SemaphoreHandle_t m = flush_mutex();
    if (m && xSemaphoreTake(m, pdMS_TO_TICKS(500)) != pdTRUE) return false;
    if (displayReady()) {
        const uint16_t red = 0xF800, white = 0xFFFF;
        for (int i = 0; i < PANEL_W * PANEL_H; ++i) fb_[i] = red;
        for (int y = 40; y < 60; ++y) for (int x = 40; x < PANEL_W - 40; ++x) fb_[y * PANEL_W + x] = white;
        for (int y = PANEL_H - 60; y < PANEL_H - 40; ++y) for (int x = 40; x < PANEL_W - 40; ++x) fb_[y * PANEL_W + x] = white;
        flushLocked();
        setBrightness(80);
    }
    if (m) xSemaphoreGive(m);
    return true;
}
const char* Esp32HAL::resetReasonText(esp_reset_reason_t r) { return resetReasonName(r); }

std::string Esp32HAL::bootDmaReport() const {
    char a[80], b[80], c[96];
    std::snprintf(a, sizeof(a), "Before SD mount: %u", boot_dma_before_sd_);
    std::snprintf(b, sizeof(b), "After SD mount: %u", boot_dma_after_sd_);
    std::snprintf(c, sizeof(c), "After QSPI strip (%u rows): %u", (unsigned)strip_rows_, boot_dma_after_strip_);
    return std::string(a) + "\n" + b + "\n" + c;
}

std::string Esp32HAL::bootDmaShort() const {
    char line[100];
    std::snprintf(line, sizeof(line), "Boot DMA bytes: %u / %u / %u", boot_dma_before_sd_,
                  boot_dma_after_sd_, boot_dma_after_strip_);
    return line;
}

void Esp32HAL::logResetReasonToSD() {
    if (!sd_ok_) return;
    SdIoGuard sd_guard(*this);
    const char* path = "/kjv/last_reset.txt";
    const char* tmp = "/kjv/last_reset.txt.tmp";
    constexpr size_t kMaxRead = 16384;
    std::vector<std::string> lines;
    // If power was lost between removing the old file and renaming, use the temp file.
    const char* from = cardFS().exists(path) ? path : (cardFS().exists(tmp) ? tmp : nullptr);
    if (from) {
        File f = cardFS().open(from, FILE_READ);
        if (f) {
            size_t n = std::min<size_t>(f.size(), kMaxRead);
            std::string data(n, '\0');
            size_t got = n ? f.read((uint8_t*)&data[0], n) : 0;
            data.resize(got);
            f.close();
            size_t pos = 0;
            while (pos < data.size()) {
                size_t end = data.find('\n', pos);
                if (end == std::string::npos) end = data.size();
                std::string cur = data.substr(pos, std::min<size_t>(end - pos, 160));
                if (!cur.empty() && cur.back() == '\r') cur.pop_back();
                // Keep boot entries only; headers are rewritten each boot.
                if (!cur.empty() && cur[0] >= '0' && cur[0] <= '9' && cur.find(": ") != std::string::npos)
                    lines.push_back(cur);
                pos = end + 1;
                if (lines.size() > 20) lines.erase(lines.begin());
            }
        }
    }
    unsigned boot = 1;
    if (!lines.empty()) {
        unsigned prev = (unsigned)std::strtoul(lines.back().c_str(), nullptr, 10);
        if (prev > 0 && prev < 1000000) boot = prev + 1;
    }
    char line[120];
    std::snprintf(line, sizeof(line), "%u: %s", boot, reset_text_.c_str());
    lines.push_back(line);
    if (lines.size() > 20) lines.erase(lines.begin(), lines.end() - 20);
    std::string out = "KJV Pocket Bible " APP_VERSION " reset log (oldest first). Each line: boot number: previous reset reason\r\n";
    char dma[200];
    std::snprintf(dma, sizeof(dma),
                  "Boot internal DMA free bytes: before SD mount=%u; after SD mount=%u; after QSPI strip=%u; strip rows=%u\r\n",
                  boot_dma_before_sd_, boot_dma_after_sd_, boot_dma_after_strip_, (unsigned)strip_rows_);
    out += dma;
    out += backlightReport();
    out += "\r\n";
    out += touchReport();
    out += "\r\n";
    out += g_prev_run_counters;
    out += "\r\n";
    for (const auto& l : lines) { out += l; out += "\r\n"; }

    File f = cardFS().open(tmp, FILE_WRITE);
    if (!f) { Serial.println("[KJV] could not write /kjv/last_reset.txt"); return; }
    size_t wr = f.write((const uint8_t*)out.data(), out.size());
    f.flush();
    f.close();
    if (wr != out.size()) {
        if (cardFS().exists(path)) cardFS().remove(tmp);
        Serial.println("[KJV] incomplete write to /kjv/last_reset.txt");
        return;
    }
    if (cardFS().exists(path) && !cardFS().remove(path)) {
        Serial.println("[KJV] could not replace /kjv/last_reset.txt");
        return;
    }
    if (!cardFS().rename(tmp, path)) {
        Serial.println("[KJV] could not rename /kjv/last_reset.txt");
        return;
    }
    Serial.printf("[KJV] reset log: %s\n", line);
}

void Esp32HAL::startTaskWatchdog() {
    static bool started = false;
    if (started) return;
    started = true;
    esp_task_wdt_init(12, true);
    esp_task_wdt_add(NULL);
}

void Esp32HAL::startHangWatch() {
    static bool started = false;
    if (started) return;
    started = true;
    loop_alive_ms_ = ::millis();
    g_watch_hal = this;
    // Priority above the Arduino loop task (1), on the other core, so a busy UI loop
    // cannot starve the hang watch.
    xTaskCreatePinnedToCore(hangWatchTask, "kjv_hang", 4096, nullptr, 10, nullptr, 0);
    Serial.println("[KJV] hang watch started");
}

#endif

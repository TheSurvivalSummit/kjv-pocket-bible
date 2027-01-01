#pragma once
#include <cstdint>

// ============================================================================
// Easy Rebranding Configuration (MIT License)
// Change these three strings to rebrand the splash screen, home header, and About.
// ============================================================================
#ifndef APP_BRAND_NAME
#define APP_BRAND_NAME "KJV Pocket Bible"
#endif

#ifndef APP_SUBTITLE
#define APP_SUBTITLE "1769 Oxford King James Version"
#endif

#ifndef APP_VERSION
#define APP_VERSION "1.1.10"

#endif

// ============================================================================
// Freenove FNK0104N (3.5" 320x480 ST77922 QSPI TDDI ESP32-S3) Pinout
// Source: Official Freenove_ESP32_S3_Display schematic & setup headers
// ============================================================================
static constexpr int PIN_LCD_CS     = 10;
static constexpr int PIN_LCD_SCLK   = 12;
static constexpr int PIN_LCD_D0     = 11;
static constexpr int PIN_LCD_D1     = 13;
static constexpr int PIN_LCD_D2     = 14;
static constexpr int PIN_LCD_D3     = 9;
static constexpr int PIN_LCD_BL     = 41;

static constexpr int PIN_TOUCH_SDA  = 38;
static constexpr int PIN_TOUCH_SCL  = 39;
static constexpr int PIN_TOUCH_RST  = 48;
static constexpr int PIN_TOUCH_INT  = 47;
static constexpr uint8_t TOUCH_I2C_ADDR = 0x55;

static constexpr int PIN_SD_CMD     = 4;
static constexpr int PIN_SD_CLK     = 5;
static constexpr int PIN_SD_D0      = 6;
static constexpr int PIN_SD_D1      = 7;
static constexpr int PIN_SD_D2      = 2;
static constexpr int PIN_SD_D3      = 3;

// Audio amplifier (FM8002E) shutdown pin — ACTIVE-HIGH SHUTDOWN!
// Firmware drives this HIGH on line 1 of boot and NEVER initializes ES8311 or I2S.
static constexpr int PIN_AMP_SHDN   = 1;

// Battery voltage divider ADC (2:1 ratio)
static constexpr int PIN_BAT_ADC    = 8;

// User BOOT button (active LOW) & WS2812 LED (kept OFF for silent/dark sanctuary)
static constexpr int PIN_KEY_BOOT   = 0;
static constexpr int PIN_RGB_LED    = 40;

// Native panel dimensions
static constexpr int PANEL_W = 320;
static constexpr int PANEL_H = 480;

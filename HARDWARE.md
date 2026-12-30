# Hardware Reference — Freenove FNK0104N (3.5" ESP32-S3 Display)

> **⚠️ This firmware works ONLY on the Freenove FNK0104N 3.5-inch ESP32-S3 board. It will not work on other boards or displays, including the Freenove 4-inch FNK0104S.**

All pin assignments below were verified directly from Freenove's official repository:
- Repository: `https://github.com/Freenove/Freenove_ESP32_S3_Display`
- Schematic: `Schematic/3.5inch_ESP32-S3_Display_Schematic.pdf`
- Official sketches & setups: `TFT_eSPI_Setups/FNK0104N_3.5_320x480_ST77922.h`, `ST77922.h`, `ST77922_Touch.h`, `Sketch_05.1_Battery_Voltage.ino`, `Sketch_06.1_SDMMC_Test.ino`, `Sketch_07.1_Music.ino`, `Sketch_03.1_Button_RGB.ino`.

## Board Revision Check (IMPORTANT — Check the Back Silkscreen!)
Freenove makes multiple 3.5" ESP32-S3 displays that look nearly identical from the front. **Check the model printed on the back of your board before flashing:**
- **FNK0104N** *(supported by this firmware)*: 3.5" 320×480 IPS **ST77922 QSPI TDDI** (integrated capacitive touch over I2C `0x55`), SD_MMC on GPIOs 2–7.
- **FNK0103N / FNK0102H** *(different hardware!)*: Uses **ST7796** SPI display + **FT6336U** touch + different SD pins (GPIOs 38–48). If your board says `FNK0103N` or `FNK0102H` on the back, this FNK0104N binary will not drive the screen and a separate ST7796 board profile will be needed.

## Verified FNK0104N Pinout

| Subsystem | Signal | ESP32-S3 GPIO | Notes |
|---|---|---|---|
| **Display (ST77922 QSPI)** | `LCD_CS` | GPIO 10 | Chip Select |
| | `QSPI_SCLK` | GPIO 12 | 80 MHz QSPI Clock |
| | `QSPI_D0` | GPIO 11 | QSPI Data 0 |
| | `QSPI_D1` | GPIO 13 | QSPI Data 1 |
| | `QSPI_D2` | GPIO 14 | QSPI Data 2 |
| | `QSPI_D3` | GPIO 9 | QSPI Data 3 |
| | `LCD_BL` | GPIO 41 | Backlight (LEDC PWM 5 kHz, HIGH = ON) |
| **Touch (ST77922 TDDI I2C)** | `TOUCH_SDA` | GPIO 38 | I2C Data (100 kHz, addr `0x55`) |
| | `TOUCH_SCL` | GPIO 39 | I2C Clock |
| | `TOUCH_RST` | GPIO 48 | Touch Reset (active LOW) |
| | `TOUCH_INT` | GPIO 47 | Touch Interrupt |
| **MicroSD (4-bit SD_MMC)** | `SD_CMD` | GPIO 4 | 4-bit SD_MMC (1-bit fallback supported) |
| | `SD_CLK` | GPIO 5 | |
| | `SD_D0` | GPIO 6 | |
| | `SD_D1` | GPIO 7 | |
| | `SD_D2` | GPIO 2 | |
| | `SD_D3` | GPIO 3 | |
| **Audio (PERMANENTLY DISABLED)** | `AP_ENABLE` (FM8002E SHDN) | **GPIO 1** | **Driven HIGH on line 1 of boot** (FM8002E shutdown = active HIGH). Zero audio, zero pop! |
| | ES8311 I2S (`MCK/BCK/WS/DO/DI`) | 17 / 18 / 21 / 15 / 16 | Never initialized by firmware |
| **Battery Monitor** | `BAT_ADC` | GPIO 8 | 2:1 voltage divider (`Vbat = mV * 2 / 1000`) |
| **User Controls** | `BOOT / KEY` | GPIO 0 | Active LOW (returns Home / wakes sleep) |
| | `WS2812 RGB LED` | GPIO 40 | Driven LOW (kept OFF for dark sanctuaries) |

## Hardware notes

Version 1.1.9 has been confirmed working on a physical Freenove FNK0104N.

- **Flash:** the FNK0104N has 16 MB of QIO flash and an ESP32-S3R8 with 8 MB of octal PSRAM.
- **Display:** the driver byte-swaps RGB565 pixels and enables `0x21` (display inversion ON), following Freenove's ST77922 setup.
- **Waking:** press the physical **BOOT (GPIO 0)** button to wake the device from light sleep.

## MicroSD mounting and diagnostics

The FNK0104N microSD pins are CMD 4, CLK 5, D0 6, D1 7, D2 2 and D3 3.
These match the FNK0104N section of Freenove's Sketch_06.1_SDMMC_Test and the
3.5-inch schematic. The 4-inch FNK0104S uses different SD pins.
The board has its own 10 kOhm pull-ups.

The main firmware first tries Freenove's configuration: 4-bit SD_MMC at
40 MHz. If that fails, it enables internal pull-ups and tries 4-bit at 40 MHz,
4-bit and 1-bit at 20 MHz, 4-bit and 1-bit at 400 kHz, then SPI on the same
signals at 4 MHz and 400 kHz. The card is never formatted automatically.

Both the main firmware and the diagnostic mount the card before allocating
display buffers and keep the first successful mount. Mounts allow three open
files. The 320x480 framebuffer and large Bible and search data are stored in
8 MB octal PSRAM; only a 12-row (7680-byte) display DMA strip is kept in
internal RAM. If a later mount fails for lack of memory, the firmware frees
the display buffers, retries, and reallocates them. Memory before and after
mounting is logged and shown on the diagnostic and on the main About screen.

The Arduino-ESP32 2.0.17 FATFS library is built without exFAT support.
The firmware reads the card's boot sectors directly and shows
"Card is exFAT" / "Format as FAT32" when it detects exFAT.
If the card is missing or removed, the device shows an SD message and does not
substitute any Bible text.

Build the diagnostic with:

    pio run -e diag
    python3 scripts/package_release.py --diag

Flash only release/KJV-Diagnostic.bin at address 0x0. The diagnostic stops at the first mode that mounts
and shows each attempt, plus the card type, capacity and filesystem.
"pu" means internal pull-ups are enabled. To return to the Bible, flash only
the main merged firmware at 0x0 and power-cycle the board.

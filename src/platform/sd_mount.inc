
// Freenove FNK0104N schematic and Sketch_06.1: CLK 5, CMD 4, D0 6, D1 7, D2 2, D3 3.
namespace {
struct CardInfo {
    bool present = false;
    uint32_t mb = 0;
    const char* type = "none";
    const char* fs = "unknown";
    esp_err_t err = ESP_OK;
};
CardInfo g_card;

struct HeapSnap { unsigned internal = 0, internal_max = 0, dma = 0, dma_max = 0, psram = 0; };
HeapSnap g_heap[2];
HeapSnap heapNow() {
    HeapSnap h;
    h.internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    h.internal_max = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    h.dma = heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    h.dma_max = heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    h.psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    return h;
}
void logHeap(const char* stage, const HeapSnap& h) {
    Serial.printf("[KJV] heap %s: internal free %u, largest %u; DMA free %u, largest %u; PSRAM free %u\n",
                  stage, h.internal, h.internal_max, h.dma, h.dma_max, h.psram);
}
std::vector<std::string> g_sd_attempts;
bool g_use_spi = false;
bool g_pullups = true;
bool g_spi_started = false;
esp_err_t g_last_mount = ESP_OK;
esp_err_t g_last_card = ESP_OK;
char g_sd_levels[64] = "";
#ifdef KJV_DIAGNOSTIC
std::vector<std::string> g_diag_files;
#endif

SPIClass& sdSpi() { static SPIClass spi(HSPI); return spi; }
fs::FS& cardFS() {
    if (g_use_spi) return SD;
    return SD_MMC;
}

uint32_t le32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
const char* fsOf(const uint8_t* b) {
    if (std::memcmp(b + 3, "EXFAT   ", 8) == 0) return "exFAT";
    if (std::memcmp(b + 3, "NTFS    ", 8) == 0) return "NTFS";
    if (std::memcmp(b + 82, "FAT32   ", 8) == 0) return "FAT32";
    if (std::memcmp(b + 54, "FAT16   ", 8) == 0) return "FAT16";
    if (std::memcmp(b + 54, "FAT12   ", 8) == 0) return "FAT12";
    return nullptr;
}
template <typename Read>
const char* detectFs(uint8_t* b, Read read) {
    const char* result = "unknown";
        if (read(0)) {
            const char* fs = fsOf(b);
            if (fs) result = fs;
            else if (b[510] == 0x55 && b[511] == 0xAA) {
                uint32_t parts[4];
                bool gpt = false;
                for (int i = 0; i < 4; ++i) {
                    parts[i] = le32(b + 446 + i * 16 + 8);
                    if (b[446 + i * 16 + 4] == 0xEE) gpt = true;
                }
                if (gpt && read(1) && std::memcmp(b, "EFI PART", 8) == 0) {
                    uint32_t entries = le32(b + 72);
                    uint32_t entry_size = le32(b + 84);
                    if (entry_size >= 128 && entry_size <= 512 && (512 % entry_size) == 0 && read(entries)) {
                        for (uint32_t i = 0; i < 4; ++i) parts[i] = 0;
                        for (uint32_t i = 0; i < 4 && i < 512 / entry_size; ++i)
                            parts[i] = le32(b + i * entry_size + 32);
                    }
                }
                for (int i = 0; i < 4; ++i) {
                    if (!parts[i] || !read(parts[i])) continue;
                    fs = fsOf(b);
                    if (fs) { result = fs; break; }
                }
            }
        }

    return result;
}

void captureCard(sdmmc_card_t* card) {
    CardInfo info;
    info.present = true;
    if (card->csd.sector_size == 512) {
        info.mb = (uint32_t)((uint64_t)card->csd.capacity * card->csd.sector_size / (1024 * 1024));
    }
    if (card->is_mmc) info.type = "MMC";
    else if (info.mb > 32768) info.type = "SDXC";
    else if (card->ocr & SD_OCR_SDHC_CAP) info.type = "SDHC";
    else info.type = "SDSC";
    uint8_t* b = (uint8_t*)heap_caps_malloc(512, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (b) {
        if (card->csd.sector_size == 512)
            info.fs = detectFs(b, [&](size_t s) { return sdmmc_read_sectors(card, b, s, 1) == ESP_OK; });
        heap_caps_free(b);
    }
    if (g_card.present && std::strcmp(info.fs, "unknown") == 0) info.fs = g_card.fs;
    g_card = info;
}

void sdPullups() {
    const int pins[] = {PIN_SD_CMD, PIN_SD_D0, PIN_SD_D1, PIN_SD_D2, PIN_SD_D3};
    for (int p : pins) gpio_set_pull_mode((gpio_num_t)p, GPIO_PULLUP_ONLY);
}
} // namespace

extern "C" esp_err_t __real_sdmmc_host_init_slot(int slot, const sdmmc_slot_config_t* cfg);
extern "C" esp_err_t __wrap_sdmmc_host_init_slot(int slot, const sdmmc_slot_config_t* cfg) {
    sdmmc_slot_config_t c = *cfg;
    if (g_pullups) c.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    return __real_sdmmc_host_init_slot(slot, &c);
}

extern "C" esp_err_t __real_sdmmc_card_init(const sdmmc_host_t* host, sdmmc_card_t* card);
extern "C" esp_err_t __wrap_sdmmc_card_init(const sdmmc_host_t* host, sdmmc_card_t* card) {
    esp_err_t e = __real_sdmmc_card_init(host, card);
    g_last_card = e;
    // Record the card and filesystem before FATFS tries to mount, even if FATFS fails later.
    if (e == ESP_OK) captureCard(card);
    return e;
}

extern "C" esp_err_t __real_esp_vfs_fat_sdmmc_mount(const char* base, const sdmmc_host_t* host,
    const void* slot, const esp_vfs_fat_mount_config_t* cfg, sdmmc_card_t** out);
extern "C" esp_err_t __wrap_esp_vfs_fat_sdmmc_mount(const char* base, const sdmmc_host_t* host,
    const void* slot, const esp_vfs_fat_mount_config_t* cfg, sdmmc_card_t** out) {
    esp_vfs_fat_mount_config_t c = *cfg;
    c.format_if_mount_failed = false;
    c.max_files = 3;
    c.allocation_unit_size = 16384; // only used if formatting; formatting remains disabled
    g_last_mount = __real_esp_vfs_fat_sdmmc_mount(base, host, slot, &c, out);
    return g_last_mount;
}

Esp32HAL* g_sd_hal = nullptr;

namespace {
struct SdAttempt { const char* name; bool onebit; int khz; bool pullup; bool spi; };
const SdAttempt kAttempts[] = {
    {"4bit 40M exact", false, 40000, false, false},
    {"4bit 40M pu",    false, 40000, true,  false},
    {"4bit 20M pu",    false, 20000, true,  false},
    {"1bit 20M pu",    true,  20000, true,  false},
    {"4bit 400k pu",   false, 400,   true,  false},
    {"1bit 400k pu",   true,  400,   true,  false},
    {"SPI 4M pu",      false, 4000,  true,  true},
    {"SPI 400k pu",    false, 400,   true,  true},
};
constexpr int kCount = sizeof(kAttempts) / sizeof(kAttempts[0]);

void unmountAll() {
    if (g_use_spi) {
        SD.end();
        g_use_spi = false;
    } else {
        SD_MMC.end();
    }
    if (g_spi_started) {
        sdSpi().end();
        g_spi_started = false;
        const int pins[] = {PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0, PIN_SD_D1, PIN_SD_D2, PIN_SD_D3};
        for (int p : pins) gpio_reset_pin((gpio_num_t)p);
    }
}

bool rawProbe(bool onebit) {
    unmountAll();
    g_pullups = true;
    sdPullups();
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.flags = onebit ? SDMMC_HOST_FLAG_1BIT : SDMMC_HOST_FLAG_4BIT;
    host.slot = SDMMC_HOST_SLOT_1;
    host.max_freq_khz = SDMMC_FREQ_PROBING;
    host.command_timeout_ms = 1000;
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.clk = (gpio_num_t)PIN_SD_CLK;
    slot.cmd = (gpio_num_t)PIN_SD_CMD;
    slot.d0 = (gpio_num_t)PIN_SD_D0;
    slot.d1 = (gpio_num_t)PIN_SD_D1;
    slot.d2 = (gpio_num_t)PIN_SD_D2;
    slot.d3 = (gpio_num_t)PIN_SD_D3;
    slot.width = onebit ? 1 : 4;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    esp_err_t e = sdmmc_host_init();
    if (e != ESP_OK) {
        Serial.printf("[KJV] raw SD host init: %s\n", esp_err_to_name(e));
        return false;
    }
    e = sdmmc_host_init_slot(host.slot, &slot);
    sdmmc_card_t* card = (sdmmc_card_t*)std::calloc(1, sizeof(sdmmc_card_t));
    if (!card) e = ESP_ERR_NO_MEM;
    if (e == ESP_OK) e = sdmmc_card_init(&host, card);
    Serial.printf("[KJV] raw SD %s 400kHz: %s\n", onebit ? "1-bit" : "4-bit", esp_err_to_name(e));
    std::free(card);
    sdmmc_host_deinit();
    return e == ESP_OK;
}

bool tryMount(const SdAttempt& a) {
    if (g_sd_hal && g_sd_hal->loop_alive_ms_) g_sd_hal->noteLoopAlive();
    unmountAll();
    g_pullups = a.pullup;
    if (a.pullup) sdPullups();
    bool ok = false;
    g_last_mount = ESP_FAIL;
    g_last_card = ESP_FAIL;
    if (!a.spi) {
        if (!SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0, PIN_SD_D1, PIN_SD_D2, PIN_SD_D3))
            Serial.println("[KJV] SD_MMC.setPins failed");
        ok = SD_MMC.begin("/sdcard", a.onebit, false, a.khz, 3);
        if (ok && SD_MMC.cardType() == CARD_NONE) { SD_MMC.end(); ok = false; }
    } else {
        // SPI on the same SD signals: CS=D3, MOSI=CMD, MISO=D0, SCK=CLK.
        const int pins[] = {PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0, PIN_SD_D1, PIN_SD_D2, PIN_SD_D3};
        for (int p : pins) gpio_reset_pin((gpio_num_t)p);
        sdPullups();
        // Unused SPI data lines D1 and D2 stay released and pulled high.
        pinMode(PIN_SD_D1, INPUT_PULLUP);
        pinMode(PIN_SD_D2, INPUT_PULLUP);
        pinMode(PIN_SD_D3, OUTPUT);
        digitalWrite(PIN_SD_D3, HIGH);
        sdSpi().begin(PIN_SD_CLK, PIN_SD_D0, PIN_SD_CMD, PIN_SD_D3);
        g_spi_started = true;
        ok = SD.begin(PIN_SD_D3, sdSpi(), (uint32_t)a.khz * 1000, "/sdcard", 3, false);
        if (ok) {
            g_use_spi = true;
            if (!g_card.present) {
                g_card.present = true;
                g_card.mb = (uint32_t)(SD.cardSize() / (1024 * 1024));
                uint8_t t = SD.cardType();
                g_card.type = t == CARD_MMC ? "MMC" : g_card.mb > 32768 ? "SDXC" : t == CARD_SDHC ? "SDHC" : "SDSC";
            }
            if (std::strcmp(g_card.fs, "unknown") == 0) {
                uint8_t b[512];
                g_card.fs = detectFs(b, [&](size_t s) { return SD.readRAW(b, (uint32_t)s); });
            }
        } else {
            unmountAll();
        }
    }
    char line[96];
    if (ok) snprintf(line, sizeof(line), "%s: OK", a.name);
    else if (a.spi) snprintf(line, sizeof(line), "%s: fail", a.name);
    else snprintf(line, sizeof(line), "%s: fail %s", a.name, esp_err_to_name(g_last_mount));
    Serial.printf("[KJV] SD %s (card init %s)\n", line, esp_err_to_name(g_last_card));
    g_sd_attempts.push_back(line);
    delay(10);
    return ok;
}

bool unsupportedFs() {
    return g_card.present && (std::strcmp(g_card.fs, "exFAT") == 0 || std::strcmp(g_card.fs, "NTFS") == 0);
}
} // namespace

fs::FS& Esp32HAL::activeSD() { return cardFS(); }

bool Esp32HAL::mountSDInternal() {
    g_sd_hal = this;
    static bool first = true;
    if (first) {
        first = false;
        // Give the card time to become ready after power is applied.
        if (millis() < 1000) delay(1000 - millis());
        const int pins[] = {PIN_SD_CMD, PIN_SD_CLK, PIN_SD_D0, PIN_SD_D1, PIN_SD_D2, PIN_SD_D3};
        for (int q : pins) pinMode(q, INPUT);
        delay(5);
        snprintf(g_sd_levels, sizeof(g_sd_levels), "Pins CMD%d CLK%d D0-3:%d%d%d%d",
            digitalRead(PIN_SD_CMD), digitalRead(PIN_SD_CLK), digitalRead(PIN_SD_D0),
            digitalRead(PIN_SD_D1), digitalRead(PIN_SD_D2), digitalRead(PIN_SD_D3));
    }
    unmountAll();
    sd_ok_ = false;
    sd_mode_ = "none";
    sd_card_mb_ = 0;
    g_sd_attempts.clear();
    g_card = CardInfo();

    g_heap[0] = heapNow();
    logHeap("before SD mount", g_heap[0]);

    for (int i = 0; i < kCount; ++i) {
        if (unsupportedFs()) break;
        if (i == 6 && !g_card.present) {
            if (!rawProbe(false)) rawProbe(true);
            if (unsupportedFs()) break;
        }
        if (tryMount(kAttempts[i])) {
            sd_ok_ = true;
            sd_mode_ = kAttempts[i].name;
            break; // keep the first successful mount
        }
    }

    g_heap[1] = heapNow();
    logHeap("after SD mount", g_heap[1]);

#ifdef KJV_DIAGNOSTIC
    g_diag_files.clear();
    if (sd_ok_) {
        const char* paths[] = {"/kjv/kjv.bin", "/kjv/kjv.idx", "/kjv.bin", "/kjv.idx"};
        for (auto path : paths) {
            char line[96];
            File file = cardFS().open(path, FILE_READ);
            if (file) {
                snprintf(line, sizeof(line), "%s YES %lu B", path, (unsigned long)file.size());
                file.close();
            } else snprintf(line, sizeof(line), "%s NO", path);
            g_diag_files.push_back(line);
        }
    }
#endif

    sd_card_mb_ = g_card.mb;
    if (!sd_ok_) {
        if (!g_card.present) sd_status_ = "no card or mount failed";
        else if (std::strcmp(g_card.fs, "exFAT") == 0) sd_status_ = "Card is exFAT. Format as FAT32";
        else if (std::strcmp(g_card.fs, "NTFS") == 0) sd_status_ = "Card is NTFS. Format as FAT32";
        else sd_status_ = "card detected, mount failed";
    } else if (!cardFS().exists("/kjv/kjv.bin") && !cardFS().exists("/kjv.bin")) {
        sd_status_ = "mounted, but kjv.bin missing";
    } else {
        sd_status_ = "mounted";
    }
    Serial.printf("[KJV] SD mount: %s (%s), %s, %u MB, FS %s\n", sd_status_, sd_mode_,
                  g_card.type, (unsigned)sd_card_mb_, g_card.fs);
    return sd_ok_;
}

const char* Esp32HAL::sdCardType() const { return g_card.type; }
const char* Esp32HAL::sdFilesystem() const { return g_card.fs; }
const char* Esp32HAL::sdPinLevels() const { return g_sd_levels; }
std::vector<std::string> Esp32HAL::sdAttempts() const { return g_sd_attempts; }
#ifdef KJV_DIAGNOSTIC
std::vector<std::string> Esp32HAL::sdFileReport() const { return g_diag_files; }
#endif

std::string Esp32HAL::heapLine(int which) const {
    HeapSnap h = which < 2 ? g_heap[which] : heapNow();
    const char* name = which == 0 ? "Before" : which == 1 ? "After" : "Now";
    char line[128];
    snprintf(line, sizeof(line), "%s KB int %u/%u DMA %u/%u", name,
             h.internal / 1024, h.internal_max / 1024, h.dma / 1024, h.dma_max / 1024);
    return line;
}

std::string Esp32HAL::memoryReport() const {
    auto text = [](const char* name, const HeapSnap& h) {
        char line[180];
        snprintf(line, sizeof(line), "%s: internal %u KB free (largest %u KB); DMA %u KB free (largest %u KB).",
                 name, h.internal / 1024, h.internal_max / 1024, h.dma / 1024, h.dma_max / 1024);
        return std::string(line);
    };
    HeapSnap now = heapNow();
    std::string out = text("Before SD mount", g_heap[0]);
    out += "\n" + text("After SD mount", g_heap[1]);
    out += "\nBoot internal DMA free (bytes):\n" + bootDmaReport();
    out += "\n" + backlightReport();
    out += "\n" + touchReport();
    out += "\n" + text("Now", now);
    char line[128];
    snprintf(line, sizeof(line), "\nPSRAM free: %u KB. SD: %s.", now.psram / 1024, sd_ok_ ? sd_mode_ : sd_status_);
    out += line;
    return out;
}

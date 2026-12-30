#include "hal_sim.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <zlib.h>

SimHAL::SimHAL(const std::string& sd_root, bool sd_present)
    : sd_root_(sd_root), sd_present_(sd_present), fb_(PANEL_W * PANEL_H, 0) {
    boot(false);
}

void SimHAL::boot(bool touch_before_display) {
    chip_.reset(new St77922TouchChipSim());
    touch_.reset(new TouchDriver(*chip_));
    boot_order_.clear();
    auto display = [&]() { chip_->displaySleepOut(); boot_order_.push_back(BootStep::Display); };
    auto touch = [&]() { touch_->beginAfterDisplay(); boot_order_.push_back(BootStep::Touch); };
    if (touch_before_display) {
        boot_order_.push_back(BootStep::DisplayBuffers);
        boot_order_.push_back(BootStep::MountSD);
        touch();
        display();
        return;
    }
    runHardwareBoot([&](BootStep s) {
        switch (s) {
            case BootStep::MountSD: boot_order_.push_back(s); break;
            case BootStep::DisplayStrip: boot_order_.push_back(s); break;
            case BootStep::DisplayBuffers: boot_order_.push_back(s); break;
            case BootStep::Display: display(); break;
            case BootStep::Touch: touch(); break;
        }
    });
}

void SimHAL::rebootWithTouchBeforeDisplay() { boot(true); }

void SimHAL::setTouch(bool down, int16_t x, int16_t y) {
    // Convert logical coordinates back to physical panel coordinates.
    int rx = x, ry = y;
    if (landscape_) { rx = PANEL_W - 1 - y; ry = x; }
    if (down) chip_->fingerDown(rx, ry);
    else chip_->fingerUp();
}

void SimHAL::setLandscape(bool landscape) {
    landscape_ = landscape;
    fb_.assign(width() * height(), 0);
}

uint64_t SimHAL::micros() const {
    using namespace std::chrono;
    return (uint64_t)duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

std::string SimHAL::resolvePath(const char* path) const {
    if (!path) return sd_root_;
    if (path[0] == '/') return sd_root_ + path;
    return sd_root_ + "/" + path;
}

bool SimHAL::fileExists(const char* path) {
    if (!sd_present_) return false;
    struct stat st;
    return ::stat(resolvePath(path).c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

size_t SimHAL::fileSize(const char* path) {
    if (!sd_present_) return 0;
    struct stat st;
    if (::stat(resolvePath(path).c_str(), &st) != 0) return 0;
    return (size_t)st.st_size;
}

bool SimHAL::readFileRange(const char* path, size_t offset, void* dst, size_t len) {
    if (!sd_present_) return false;
    FILE* f = std::fopen(resolvePath(path).c_str(), "rb");
    if (!f) return false;
    if (std::fseek(f, (long)offset, SEEK_SET) != 0) { std::fclose(f); return false; }
    size_t got = std::fread(dst, 1, len, f);
    std::fclose(f);
    return got == len;
}

bool SimHAL::writeFileAtomic(const char* path, const void* src, size_t len) {
    if (!sd_present_) return false;
    std::string full = resolvePath(path);
    std::string tmp = full + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    size_t wr = std::fwrite(src, 1, len, f);
    std::fclose(f);
    if (wr != len) return false;
    sim_ms_ += save_delay_ms_;
    ++save_count_;
    return std::rename(tmp.c_str(), full.c_str()) == 0;
}

static void writeBe32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back((uint8_t)(v >> 24));
    out.push_back((uint8_t)(v >> 16));
    out.push_back((uint8_t)(v >> 8));
    out.push_back((uint8_t)(v & 0xFF));
}

static void writePngChunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t len) {
    writeBe32(out, (uint32_t)len);
    size_t type_pos = out.size();
    out.insert(out.end(), type, type + 4);
    if (len > 0) out.insert(out.end(), data, data + len);
    uint32_t crc = (uint32_t)crc32(0L, out.data() + type_pos, (uInt)(4 + len));
    writeBe32(out, crc);
}

bool SimHAL::savePNG(const std::string& png_path) const {
    int w = width(), h = height();
    std::vector<uint8_t> raw;
    raw.reserve((size_t)h * (1 + (size_t)w * 3));
    for (int y = 0; y < h; ++y) {
        raw.push_back(0); // filter type 0 (None)
        for (int x = 0; x < w; ++x) {
            uint16_t c = fb_[y * w + x];
            uint8_t r = (uint8_t)(((c >> 11) & 0x1F) * 255 / 31);
            uint8_t g = (uint8_t)(((c >> 5)  & 0x3F) * 255 / 63);
            uint8_t b = (uint8_t)((c & 0x1F)         * 255 / 31);
            raw.push_back(r);
            raw.push_back(g);
            raw.push_back(b);
        }
    }

    uLongf comp_len = compressBound((uLong)raw.size());
    std::vector<uint8_t> comp(comp_len);
    if (compress2(comp.data(), &comp_len, raw.data(), (uLong)raw.size(), 6) != Z_OK) return false;
    comp.resize(comp_len);

    std::vector<uint8_t> png;
    static const uint8_t SIG[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    png.insert(png.end(), SIG, SIG + 8);

    std::vector<uint8_t> ihdr;
    writeBe32(ihdr, (uint32_t)w);
    writeBe32(ihdr, (uint32_t)h);
    ihdr.push_back(8); // bit depth
    ihdr.push_back(2); // RGB
    ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    writePngChunk(png, "IHDR", ihdr.data(), ihdr.size());
    writePngChunk(png, "IDAT", comp.data(), comp.size());
    writePngChunk(png, "IEND", nullptr, 0);

    FILE* f = std::fopen(png_path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(png.data(), 1, png.size(), f) == png.size();
    std::fclose(f);
    return ok;
}

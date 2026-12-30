#pragma once
#include "../src/core/firmware_update.h"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <cstdio>
#include <cstring>

class SimUpdateHost : public fwupdate::Host {
public:
    std::string root;
    std::vector<uint8_t> active = {'o','l','d'};
    std::vector<uint8_t> inactive;
    int begins = 0;
    int lastPercent = -1;
    bool failWrite = false, failFinish = false, failRename = false, failActivate = false, corruptFlash = false;

    explicit SimUpdateHost(const std::string& r) : root(r) {}
    bool begin(size_t) override { ++begins; inactive.clear(); return true; }
    bool write(const uint8_t* d, size_t n) override {
        if (failWrite) return false;
        inactive.insert(inactive.end(), d, d + n);
        return true;
    }
    bool finish() override { return !failFinish; }
    void abort() override { inactive.clear(); }
    bool readFlash(size_t off, uint8_t* dst, size_t n) override {
        if (off + n > inactive.size()) return false;
        std::memcpy(dst, inactive.data() + off, n);
        if (corruptFlash && n) dst[0] ^= 1;
        return true;
    }
    bool activate() override {
        if (failActivate) return false;
        active = inactive;
        return true;
    }
    bool replaceFile(const char* from, const char* to) override {
        if (failRename) return false;
        std::error_code ec;
        std::filesystem::remove(root + to, ec);
        return std::rename((root + from).c_str(), (root + to).c_str()) == 0;
    }
    void progress(const char*, int pct) override { if (pct >= 0) lastPercent = pct; }
};

namespace updatetest {
using Bytes = std::vector<uint8_t>;

inline Bytes readFile(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return Bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
inline void writeFile(const std::string& p, const Bytes& b) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(b.data()), (std::streamsize)b.size());
}
inline void put32(Bytes& b, size_t p, uint32_t v) {
    for (int i = 0; i < 4; ++i) b[p+i] = (uint8_t)(v >> (8*i));
}
inline Bytes package(Bytes app, const std::string& board = fwupdate::kBoardTag) {
    Bytes tr(96, 0);
    std::memcpy(tr.data(), "KJV-SD-UPDATE-01", 16);
    put32(tr, 16, (uint32_t)app.size());
    std::memcpy(tr.data()+24, board.data(), board.size());
    fwupdate::Sha256 s;
    s.update(app.data(), app.size());
    s.finish(tr.data()+56);
    app.insert(app.end(), tr.begin(), tr.end());
    return app;
}
inline Bytes synthetic(const std::string& marker = "KJVBOARD:KJV-FNK0104N-ST77922") {
    Bytes data(20000, 0x5A);
    put32(data, 0, 0xABCD5432);
    std::memcpy(data.data()+8192-16, marker.data(), marker.size()); // crosses a read chunk boundary
    Bytes b(32, 0);
    b[0] = 0xE9; b[1] = 1; b[12] = 9; b[23] = 1;
    put32(b, 28, (uint32_t)data.size());
    b.insert(b.end(), data.begin(), data.end());
    uint8_t c = 0xEF;
    for (uint8_t x : data) c ^= x;
    size_t end = (b.size()/16 + 1)*16;
    b.resize(end, 0);
    b.back() = c;
    uint8_t h[32];
    fwupdate::Sha256 s;
    s.update(b.data(), b.size());
    s.finish(h);
    b.insert(b.end(), h, h+32);
    return b;
}
} // namespace updatetest

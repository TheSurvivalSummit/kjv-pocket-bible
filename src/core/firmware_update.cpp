#include "firmware_update.h"
#include <algorithm>
#include <cstring>
#include <new>

// Embedded in the application itself so a raw image for another board is rejected.
#ifdef ARDUINO
extern const char kjv_board_marker[];
extern const char kjv_board_marker[32] __attribute__((used)) = "KJVBOARD:KJV-FNK0104N-ST77922";
#endif

namespace fwupdate {
namespace {

uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

bool fieldEquals(const uint8_t* p, size_t n, const char* s) {
    size_t len = std::strlen(s);
    if (len > n || std::memcmp(p, s, len) != 0) return false;
    for (size_t i = len; i < n; ++i) if (p[i] != 0) return false;
    return true;
}

struct Segment { size_t start; size_t end; };
constexpr size_t kChunk = 8192;

} // namespace

Sha256::Sha256() : h_{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}, buf_{} {}

void Sha256::block(const uint8_t* p) {
    static const uint32_t k[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; ++i)
        w[i] = ((uint32_t)p[i*4] << 24) | ((uint32_t)p[i*4+1] << 16) | ((uint32_t)p[i*4+2] << 8) | p[i*4+3];
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr(w[i-15], 7) ^ rotr(w[i-15], 18) ^ (w[i-15] >> 3);
        uint32_t s1 = rotr(w[i-2], 17) ^ rotr(w[i-2], 19) ^ (w[i-2] >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    uint32_t a=h_[0], b=h_[1], c=h_[2], d=h_[3], e=h_[4], f=h_[5], g=h_[6], h=h_[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t s1 = rotr(e,6) ^ rotr(e,11) ^ rotr(e,25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = h + s1 + ch + k[i] + w[i];
        uint32_t s0 = rotr(a,2) ^ rotr(a,13) ^ rotr(a,22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = s0 + maj;
        h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    h_[0]+=a; h_[1]+=b; h_[2]+=c; h_[3]+=d; h_[4]+=e; h_[5]+=f; h_[6]+=g; h_[7]+=h;
}

void Sha256::update(const void* data, size_t len) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    total_ += len;
    while (len) {
        if (used_ == 0 && len >= 64) {
            block(p); p += 64; len -= 64;
        } else {
            size_t n = std::min(len, (size_t)64 - used_);
            std::memcpy(buf_ + used_, p, n);
            used_ += n; p += n; len -= n;
            if (used_ == 64) { block(buf_); used_ = 0; }
        }
    }
}

void Sha256::finish(uint8_t out[32]) {
    uint64_t bits = total_ * 8;
    uint8_t pad[128] = {0x80};
    size_t n = used_ < 56 ? 56 - used_ : 120 - used_;
    for (int i = 0; i < 8; ++i) pad[n + i] = (uint8_t)(bits >> (56 - i * 8));
    update(pad, n + 8);
    for (int i = 0; i < 8; ++i) {
        out[i*4] = (uint8_t)(h_[i] >> 24);
        out[i*4+1] = (uint8_t)(h_[i] >> 16);
        out[i*4+2] = (uint8_t)(h_[i] >> 8);
        out[i*4+3] = (uint8_t)h_[i];
    }
}

#ifdef ARDUINO
// Keep the marker reachable for the linker.
__attribute__((used)) static const char* const volatile keep_marker = kjv_board_marker;
#endif

bool verify(HAL& hal, size_t& image_size, uint8_t hash[32], std::string& error) {
    size_t total = hal.fileSize(kUpdatePath);
    if (total < 288 + kTrailerSize || total > kMaxImage + kTrailerSize) {
        error = "Update file has an invalid size."; return false;
    }
    uint8_t tr[kTrailerSize];
    if (!hal.readFileRange(kUpdatePath, total - kTrailerSize, tr, kTrailerSize)) {
        error = "Could not read the update file."; return false;
    }
    if (std::memcmp(tr, "KJV-SD-UPDATE-01", 16) != 0) {
        error = "This is not a KJV SD update file."; return false;
    }
    if (!fieldEquals(tr + 24, 32, kBoardTag)) {
        error = "Update is for a different board."; return false;
    }
    image_size = rd32(tr + 16);
    if (image_size != total - kTrailerSize) {
        error = "Update file is incomplete."; return false;
    }

    uint8_t hdr[32];
    if (!hal.readFileRange(kUpdatePath, 0, hdr, sizeof(hdr))) {
        error = "Could not read the update file."; return false;
    }
    if (hdr[0] != 0xE9 || hdr[1] == 0 || hdr[1] > 16) {
        error = "Update is not a valid app image."; return false;
    }
    uint16_t chip = (uint16_t)hdr[12] | ((uint16_t)hdr[13] << 8);
    if (chip != 9) {  // ESP32-S3
        error = "Update is not for ESP32-S3."; return false;
    }
    uint8_t desc[4];
    if (!hal.readFileRange(kUpdatePath, 32, desc, 4) || rd32(desc) != 0xABCD5432) {
        error = "Update is not a valid app image."; return false;
    }

    std::vector<Segment> segs;
    size_t pos = 24;
    for (int i = 0; i < hdr[1]; ++i) {
        uint8_t sh[8];
        if (pos + 8 > image_size || !hal.readFileRange(kUpdatePath, pos, sh, 8)) {
            error = "Update image is damaged."; return false;
        }
        size_t len = rd32(sh + 4);
        pos += 8;
        if (len > image_size - pos) {
            error = "Update image is damaged."; return false;
        }
        segs.push_back({pos, pos + len});
        pos += len;
    }
    size_t checksum_pos = ((pos / 16) + 1) * 16 - 1;
    if (hdr[23] != 1 || checksum_pos + 1 + 32 != image_size) {
        error = "Update image has an invalid layout."; return false;
    }

    std::vector<uint8_t> buf(kChunk);
    Sha256 sha, outer;
    uint8_t checksum = 0xEF, stored = 0;
    const std::string marker = "KJVBOARD:KJV-FNK0104N-ST77922";
    std::string tail;
    bool found = false;
    uint8_t embedded[32] = {0};

    for (size_t off = 0; off < image_size; off += kChunk) {
        size_t n = std::min(kChunk, image_size - off);
        if (!hal.readFileRange(kUpdatePath, off, buf.data(), n)) {
            error = "Could not read the update file."; return false;
        }
        size_t end = off + n;
        outer.update(buf.data(), n);
        size_t hashed_end = std::min(end, checksum_pos + 1);
        if (off < hashed_end) sha.update(buf.data(), hashed_end - off);
        if (checksum_pos >= off && checksum_pos < end) stored = buf[checksum_pos - off];
        for (size_t i = std::max(off, checksum_pos + 1); i < end; ++i)
            embedded[i - checksum_pos - 1] = buf[i - off];
        for (const auto& s : segs) {
            size_t a = std::max(off, s.start), b = std::min(end, s.end);
            for (size_t i = a; i < b; ++i) checksum ^= buf[i - off];
        }
        if (!found) {
            tail.append(reinterpret_cast<const char*>(buf.data()), n);
            if (tail.find(marker) != std::string::npos) { found = true; tail.clear(); }
            else if (tail.size() > marker.size() - 1) tail.erase(0, tail.size() - (marker.size() - 1));
        }
    }
    uint8_t digest[32];
    sha.finish(digest);
    outer.finish(hash);
    if (checksum != stored || std::memcmp(digest, embedded, 32) != 0 ||
        std::memcmp(hash, tr + 56, 32) != 0) {
        error = "Update checksum does not match."; return false;
    }
    if (!found) {
        error = "Update is for a different board."; return false;
    }
    error.clear();
    return true;
}

Outcome run(HAL& hal, Host& host) {
    Outcome out;
    if (!hal.sdReady() || !hal.fileExists(kUpdatePath)) return out;

    size_t size = 0;
    uint8_t expected[32] = {0};
    std::string error;
    host.progress("Checking update...", -1);
    if (!verify(hal, size, expected, error)) {
        host.replaceFile(kUpdatePath, kRejectedPath);
        out.result = Result::Rejected;
        out.message = error;
        return out;
    }

    auto fail = [&](const char* msg, bool active) {
        if (active) host.abort();
        host.replaceFile(kUpdatePath, kRejectedPath);
        out.result = Result::Failed;
        out.message = msg;
    };

    host.progress("Updating... do not power off", 0);
    if (!host.begin(size)) {
        fail("Could not prepare the update slot.", false);
        return out;
    }
    std::vector<uint8_t> buf(kChunk);
    Sha256 writing;
    int last = 0;
    for (size_t off = 0; off < size; off += kChunk) {
        size_t n = std::min(kChunk, size - off);
        if (!hal.readFileRange(kUpdatePath, off, buf.data(), n)) {
            fail("Could not read the update file.", true); return out;
        }
        writing.update(buf.data(), n);
        if (!host.write(buf.data(), n)) {
            fail("Could not write the update to flash.", true); return out;
        }
        int pct = (int)((uint64_t)(off + n) * 100 / size);
        if (pct >= last + 5 || pct == 100) {
            host.progress("Updating... do not power off", pct);
            last = pct;
        }
    }
    uint8_t digest[32];
    writing.finish(digest);
    if (std::memcmp(digest, expected, 32) != 0) {
        fail("Update file changed during writing.", true); return out;
    }
    host.progress("Verifying installed update...", 100);
    if (!host.finish()) {
        fail("Installed image failed verification.", false); return out;
    }
    Sha256 readback;
    for (size_t off = 0; off < size; off += kChunk) {
        size_t n = std::min(kChunk, size - off);
        if (!host.readFlash(off, buf.data(), n)) {
            fail("Could not verify installed update.", false); return out;
        }
        readback.update(buf.data(), n);
    }
    readback.finish(digest);
    if (std::memcmp(digest, expected, 32) != 0) {
        fail("Installed image checksum does not match.", false); return out;
    }

    // Rename before switching boot partitions so the update cannot loop.
    if (!host.replaceFile(kUpdatePath, kDonePath)) {
        fail("Could not rename the update file.", false); return out;
    }
    if (!host.activate()) {
        host.replaceFile(kDonePath, kRejectedPath);
        out.result = Result::Failed;
        out.message = "Could not activate the new firmware.";
        return out;
    }
    out.result = Result::Installed;
    out.message = "Update complete. Restarting...";
    host.progress(out.message.c_str(), 100);
    return out;
}

} // namespace fwupdate

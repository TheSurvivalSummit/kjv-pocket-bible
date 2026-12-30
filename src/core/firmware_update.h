#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include "../platform/hal.h"

// SD update file = ESP32-S3 application image + 96-byte trailer:
//   0..15   "KJV-SD-UPDATE-01"
//  16..19   application size (little-endian uint32)
//  20..23   reserved (0)
//  24..55   board tag, NUL-padded
//  56..87   SHA-256 of the application image
//  88..95   reserved (0)
namespace fwupdate {

constexpr const char* kUpdatePath = "/kjv-update.bin";
constexpr const char* kDonePath = "/kjv-update.done";
constexpr const char* kRejectedPath = "/kjv-update.rejected";
constexpr const char* kBoardTag = "KJV-FNK0104N-ST77922";
constexpr size_t kTrailerSize = 96;
constexpr size_t kMaxImage = 0x400000;

class Sha256 {
public:
    Sha256();
    void update(const void* data, size_t len);
    void finish(uint8_t out[32]);
private:
    void block(const uint8_t* p);
    uint32_t h_[8];
    uint8_t buf_[64];
    size_t used_ = 0;
    uint64_t total_ = 0;
};

class Host {
public:
    virtual ~Host() = default;
    virtual bool begin(size_t size) = 0;
    virtual bool write(const uint8_t* data, size_t len) = 0;
    virtual bool finish() = 0;                       // validate the flashed image
    virtual void abort() = 0;
    virtual bool readFlash(size_t offset, uint8_t* dst, size_t len) = 0;
    virtual bool activate() = 0;                     // switch boot partition
    virtual bool replaceFile(const char* from, const char* to) = 0;
    virtual void progress(const char* stage, int percent) = 0;
};

enum class Result { None, Installed, Rejected, Failed };

struct Outcome {
    Result result = Result::None;
    std::string message;
};

bool verify(HAL& hal, size_t& image_size, uint8_t hash[32], std::string& error);
Outcome run(HAL& hal, Host& host);

} // namespace fwupdate

#pragma once
#include <cstdint>
#include <cstddef>

// Hardware abstraction under the touch driver. On the board this is Arduino Wire
// plus the RST48/INT47 pins (platform/hal_esp32.cpp). In the simulator it is a
// model of the ST77922 TDDI touch controller (platform/touch_chip_sim.cpp).
// The driver code itself (platform/touch_driver.cpp) is identical in both.
class TouchIo {
public:
    virtual ~TouchIo() = default;
    virtual bool probe(uint8_t addr) = 0;
    // 16-bit register address (ST77922, GT911)
    virtual bool readReg16(uint8_t addr, uint16_t reg, uint8_t* buf, size_t len) = 0;
    // 8-bit register address (FT6336/FT5x06)
    virtual bool readReg8(uint8_t addr, uint8_t reg, uint8_t* buf, size_t len) = 0;
    virtual bool gt911Read(uint8_t addr, uint16_t reg, uint8_t* buf, size_t len) = 0;
    virtual void gt911Clear(uint8_t addr) = 0;
    // Freenove ST77922_TOUCH::reset(): RST low 100 ms, RST high 100 ms.
    virtual void resetTouchController() = 0;
    virtual void delayMs(uint32_t ms) = 0;
    virtual uint32_t millis() = 0;
    virtual int intLevel() = 0;
    virtual void log(const char* line) = 0;
};

// Boot order shared by the firmware and the simulator, so the simulator runs the
// same order the board does. The ST77922 touch side only answers on I2C after the
// display init has sent Sleep Out (0x11), so touch must come after the display.
// Since 1.1.6 the display comes up first and shows a boot screen with the backlight
// on before the SD card is mounted, so a slow or stuck SD mount is never a black screen.
enum class BootStep : uint8_t { MountSD, DisplayBuffers, Display, DisplayStrip, Touch };
template <typename Fn>
inline void runHardwareBoot(Fn&& step) {
    step(BootStep::DisplayBuffers);
    step(BootStep::Display);
    step(BootStep::MountSD);
    step(BootStep::DisplayStrip);
    step(BootStep::Touch);
}

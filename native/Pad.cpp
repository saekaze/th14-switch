#include "Pad.hpp"
#include <cmath>
#ifdef __SWITCH__
#include <switch.h>
#endif

extern "C" void th11_key(unsigned scan, unsigned down);

namespace th14n {
namespace {
#ifdef __SWITCH__
PadState pad;
#endif
std::uint64_t held = 0;
std::int32_t stick_x = 0, stick_y = 0;
bool plus_down = false;
}

void pad_init() {
#ifdef __SWITCH__
    padConfigureInput(8, HidNpadStyleSet_NpadStandard);
    padInitializeAny(&pad);
#endif
}

void pad_poll() {
#ifdef __SWITCH__
    padUpdate(&pad);
    held = padGetButtons(&pad);
    const HidAnalogStickState s = padGetStickPos(&pad, 0);
    const auto scale = [](int v) { return std::int32_t(std::lround(double(v) / 32767.0 * 1000.0)); };
    stick_x = scale(s.x); stick_y = -scale(s.y);
    // + is Escape (pause, back in menus), like the keyboard of the PC release.
    const bool plus = (held & HidNpadButton_Plus) != 0;
    if (plus != plus_down) { plus_down = plus; th11_key(0x01, plus ? 1 : 0); }
#endif
}

std::uint32_t pad_sample(std::uint8_t* buttons, std::uint32_t count, std::int32_t& x, std::int32_t& y) {
    std::uint32_t mask = 0;
#ifdef __SWITCH__
    const std::uint64_t map[7] = {
        HidNpadButton_B, HidNpadButton_A, HidNpadButton_L | HidNpadButton_ZL,
        HidNpadButton_R | HidNpadButton_ZR, HidNpadButton_Plus, HidNpadButton_X, HidNpadButton_Y};
    for (std::uint32_t i = 0; i < 7 && i < count; ++i)
        if (held & map[i]) { buttons[i] = 128; mask |= 1u << i; }
    x = stick_x; y = stick_y;
    if (held & HidNpadButton_Left) x = -1000;
    if (held & HidNpadButton_Right) x = 1000;
    if (held & HidNpadButton_Up) y = -1000;
    if (held & HidNpadButton_Down) y = 1000;
#else
    (void)buttons; (void)count; x = y = 0;
#endif
    return mask;
}
}

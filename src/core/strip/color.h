#pragma once
// Platform-free colour primitives, RNG and colour order for LED strip effects.
// No Arduino headers - natively unit-tested (test/test_stripcore).
#include <cstdint>
#include <cstring>

namespace core
{
namespace strip
{

struct Rgb
{
    uint8_t r, g, b;
    bool operator==(const Rgb &o) const { return r == o.r && g == o.g && b == o.b; }
    bool operator!=(const Rgb &o) const { return !(*this == o); }
};

constexpr uint16_t MAX_STRIP_LEDS = 300;
constexpr uint16_t DEFAULT_STRIP_LENGTH = 60;
constexpr uint32_t FRAME_INTERVAL_MS = 54;

constexpr Rgb BLACK{0, 0, 0};
constexpr Rgb LAWN_GREEN{0x7C, 0xFC, 0x00};
constexpr Rgb BLUE{0, 0, 255};
constexpr Rgb RED{255, 0, 0};
constexpr Rgb YELLOW{255, 255, 0};
constexpr Rgb WHITE{255, 255, 255};

// xorshift32 with FastLED-style ranged helpers.
class Rng
{
public:
    explicit Rng(uint32_t seed) : _s(seed ? seed : 1) {}

    uint8_t random8() { return static_cast<uint8_t>(next() >> 8); }
    uint8_t random8(uint8_t lim) { return static_cast<uint8_t>((static_cast<uint16_t>(random8()) * lim) >> 8); }
    uint8_t random8(uint8_t min, uint8_t lim)
    {
        if (lim <= min)
            return min;
        return static_cast<uint8_t>(min + random8(static_cast<uint8_t>(lim - min)));
    }
    uint16_t random16() { return static_cast<uint16_t>(next() >> 8); }
    uint16_t random16(uint16_t lim) { return static_cast<uint16_t>((static_cast<uint32_t>(random16()) * lim) >> 16); }

private:
    uint32_t next()
    {
        _s ^= _s << 13;
        _s ^= _s >> 17;
        _s ^= _s << 5;
        return _s;
    }
    uint32_t _s;
};

// FastLED HeatColor.
inline Rgb heatColor(uint8_t temperature)
{
    uint8_t t192 = static_cast<uint8_t>(((static_cast<uint16_t>(temperature) * 191) >> 8) + (temperature ? 1 : 0));
    uint8_t ramp = static_cast<uint8_t>((t192 & 0x3F) << 2);
    if (t192 & 0x80)
        return Rgb{255, 255, ramp};
    if (t192 & 0x40)
        return Rgb{255, ramp, 0};
    return Rgb{ramp, 0, 0};
}

// NeoPixelBus Dim.
inline Rgb dim(Rgb c, uint8_t ratio)
{
    uint16_t k = static_cast<uint16_t>(ratio) + 1;
    return Rgb{static_cast<uint8_t>((c.r * k) >> 8), static_cast<uint8_t>((c.g * k) >> 8),
               static_cast<uint8_t>((c.b * k) >> 8)};
}

// NeoPixelBus LinearBlend.
inline Rgb blend(Rgb a, Rgb b, float progress)
{
    auto ch = [progress](uint8_t x, uint8_t y)
    {
        return static_cast<uint8_t>(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * progress);
    };
    return Rgb{ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b)};
}

inline Rgb grey(uint8_t v) { return Rgb{v, v, v}; }

enum class ColorOrder : uint8_t
{
    RGB,
    RBG,
    GRB,
    GBR,
    BRG,
    BGR
};

inline const char *toWireString(ColorOrder o)
{
    switch (o)
    {
    case ColorOrder::RGB:
        return "RGB";
    case ColorOrder::RBG:
        return "RBG";
    case ColorOrder::GRB:
        return "GRB";
    case ColorOrder::GBR:
        return "GBR";
    case ColorOrder::BRG:
        return "BRG";
    case ColorOrder::BGR:
        return "BGR";
    }
    return "GRB";
}

inline ColorOrder colorOrderFromWire(const char *s)
{
    if (!s)
        return ColorOrder::GRB;
    const ColorOrder all[] = {ColorOrder::RGB, ColorOrder::RBG, ColorOrder::GRB,
                              ColorOrder::GBR, ColorOrder::BRG, ColorOrder::BGR};
    for (ColorOrder o : all)
        // cppcheck-suppress useStlAlgorithm
        if (std::strcmp(s, toWireString(o)) == 0)
            return o;
    return ColorOrder::GRB;
}

// out = byte sequence sent on the wire.
inline void applyOrder(ColorOrder o, Rgb c, uint8_t out[3])
{
    switch (o)
    {
    case ColorOrder::RGB:
        out[0] = c.r;
        out[1] = c.g;
        out[2] = c.b;
        break;
    case ColorOrder::RBG:
        out[0] = c.r;
        out[1] = c.b;
        out[2] = c.g;
        break;
    case ColorOrder::GRB:
        out[0] = c.g;
        out[1] = c.r;
        out[2] = c.b;
        break;
    case ColorOrder::GBR:
        out[0] = c.g;
        out[1] = c.b;
        out[2] = c.r;
        break;
    case ColorOrder::BRG:
        out[0] = c.b;
        out[1] = c.r;
        out[2] = c.g;
        break;
    case ColorOrder::BGR:
        out[0] = c.b;
        out[1] = c.g;
        out[2] = c.r;
        break;
    }
}

} // namespace strip
} // namespace core

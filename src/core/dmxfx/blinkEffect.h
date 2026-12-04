#pragma once
// Blink: toggles one output DMX channel between `level` and 0 - on for the
// first half of each period, off for the second - and holds a second channel
// steady at `holdLevel` (holdChannel 0 = none). A framework test effect.
#include "effect.h"

namespace core
{
namespace dmxfx
{

inline const ParamDesc kBlinkParams[] = {
    {"channel", "Output DMX channel", 1, 512, 14},
    {"periodMs", "Period (ms)", 20, 60000, 1000},
    {"level", "On level", 0, 255, 255},
    {"holdChannel", "Steady DMX channel (0 = none)", 0, 512, 15},
    {"holdLevel", "Steady level", 0, 255, 255},
};
constexpr uint8_t kBlinkParamCount = sizeof(kBlinkParams) / sizeof(kBlinkParams[0]);

class BlinkEffect : public Effect
{
public:
    explicit BlinkEffect(const int32_t *p)
        : _channel(static_cast<uint16_t>(p[0])), _period(static_cast<uint32_t>(p[1])),
          _level(static_cast<uint8_t>(p[2])), _holdChannel(static_cast<uint16_t>(p[3])),
          _holdLevel(static_cast<uint8_t>(p[4]))
    {
    }

    void render(uint32_t elapsedMs, DmxOut &out, Rng &) override
    {
        const bool on = (elapsedMs % _period) < _period / 2;
        out.set(_channel, on ? _level : 0);
        if (_holdChannel)
            out.set(_holdChannel, _holdLevel);
    }

private:
    uint16_t _channel;
    uint32_t _period;
    uint8_t _level;
    uint16_t _holdChannel;
    uint8_t _holdLevel;
};

inline std::unique_ptr<Effect> createBlink(const int32_t *params)
{
    return std::unique_ptr<Effect>(new BlinkEffect(params));
}

} // namespace dmxfx
} // namespace core

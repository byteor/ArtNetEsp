#pragma once
// Embers: a glowing campfire charcoal on one RGB + dimmer fixture.
//
// The glow is a slow random walk: each step moves the level by at most
// `variation` from where it is (drifting back toward the middle of its range,
// so it never sticks at an edge) and fades there over a random time between
// half of `changeMs` and `changeMs`. Colour follows heat like real coal -
// brighter is yellower, dimmer is deeper red - with a little random tint.
// Now and then (`flareChance`) a step is a flare: a slow 0.8-2 s swell of
// half to 1.5x `variation`, never two in a row, which the following steps
// let die down again. The
// fixture's dimmer channel is held at `brightness`; channels set to 0 are not
// written.
#include "effect.h"

namespace core
{
namespace dmxfx
{

inline const ParamDesc kEmbersParams[] = {
    {"redChannel", "Red DMX channel", 0, 512, 16},
    {"greenChannel", "Green DMX channel", 0, 512, 17},
    {"blueChannel", "Blue DMX channel (0 = none)", 0, 512, 18},
    {"dimmerChannel", "Brightness DMX channel (0 = none)", 0, 512, 19},
    {"brightness", "Brightness", 0, 255, 255},
    {"minLevel", "Darkest glow", 0, 255, 60},
    {"maxLevel", "Brightest glow", 0, 255, 230},
    {"variation", "Max change per step", 1, 255, 30},
    {"changeMs", "Slowest change (ms)", 100, 10000, 2500},
    {"flareChance", "Flare chance", 0, 255, 25},
};
constexpr uint8_t kEmbersParamCount = sizeof(kEmbersParams) / sizeof(kEmbersParams[0]);

class EmbersEffect : public Effect
{
public:
    // Green at full yellow, relative to red: a pure 255/255 "yellow" reads
    // greenish on most RGB fixtures, so yellow is capped at about 70%.
    static constexpr uint16_t YELLOW_GREEN = 180;
    // Flares rise over a random FLARE_MIN_MS .. FLARE_MAX_MS.
    static constexpr uint32_t FLARE_MIN_MS = 800;
    static constexpr uint32_t FLARE_MAX_MS = 2000;
    static constexpr uint32_t MIN_STEP_MS = 40;
    // Random tint on top of the heat colour, +-TINT (of 255).
    static constexpr int TINT = 15;

    explicit EmbersEffect(const int32_t *p)
        : _r(static_cast<uint16_t>(p[0])), _g(static_cast<uint16_t>(p[1])), _b(static_cast<uint16_t>(p[2])),
          _dim(static_cast<uint16_t>(p[3])), _brightness(static_cast<uint8_t>(p[4])),
          _minLevel(static_cast<uint8_t>(p[5])), _maxLevel(static_cast<uint8_t>(p[6] < p[5] ? p[5] : p[6])),
          _variation(static_cast<uint8_t>(p[7])), _changeMs(static_cast<uint32_t>(p[8])),
          _flareChance(static_cast<uint8_t>(p[9]))
    {
        _level = _toLevel = static_cast<uint8_t>((_minLevel + _maxLevel) / 2);
        _hue = _toHue = heatHue(_level, 0);
    }

    void render(uint32_t elapsedMs, DmxOut &out, Rng &rng) override
    {
        if (!_started)
        {
            _started = true;
            _stepStart = elapsedMs;
            nextStep(rng);
        }
        // Advance through finished steps; if far behind (long stall), just
        // start a fresh step from now instead of replaying them.
        for (int guard = 0; elapsedMs - _stepStart >= _stepMs; guard++)
        {
            _level = _toLevel;
            _hue = _toHue;
            _stepStart = guard < 8 ? _stepStart + _stepMs : elapsedMs;
            nextStep(rng);
        }
        // Eased (smoothstep) fade from the step's start to its target.
        uint32_t t = ((elapsedMs - _stepStart) << 8) / _stepMs; // 0..255
        uint32_t e = (t * t * (768 - 2 * t)) >> 16;             // 0..255
        uint8_t level = lerp(_level, _toLevel, e);
        uint8_t hue = lerp(_hue, _toHue, e);

        uint8_t green = static_cast<uint8_t>((static_cast<uint32_t>(level) * hue * YELLOW_GREEN) / (255u * 255u));
        if (_r)
            out.set(_r, level);
        if (_g)
            out.set(_g, green);
        if (_b)
            out.set(_b, 0);
        if (_dim)
            out.set(_dim, _brightness);
    }

private:
    static uint8_t lerp(uint8_t a, uint8_t b, uint32_t e)
    {
        return static_cast<uint8_t>(a + ((static_cast<int32_t>(b) - a) * static_cast<int32_t>(e)) / 255);
    }

    // Colour from heat: the glow's position in [minLevel, maxLevel] maps to
    // deep red .. yellow, plus a tint offset.
    uint8_t heatHue(uint8_t level, int tint) const
    {
        int span = _maxLevel - _minLevel;
        int h = span > 0 ? (level - _minLevel) * 255 / span : 128;
        return clamp8(h + tint);
    }

    static uint8_t clamp8(int v) { return static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v)); }

    // A random integer in [-range, range].
    static int signedRandom(Rng &rng, int range)
    {
        return static_cast<int>(rng.random16(static_cast<uint16_t>(2 * range + 1))) - range;
    }

    void nextStep(Rng &rng)
    {
        const int lo = _minLevel, hi = _maxLevel;
        int cur = _level;
        int target;
        if (!_flaring && rng.random8() < _flareChance)
        {
            // Flare: a slow swell of half to 1.5x variation, never two in a
            // row; the following walk steps let it die down.
            _flaring = true;
            target = cur + _variation / 2 + rng.random8(_variation);
            _stepMs = FLARE_MIN_MS + rng.random16(static_cast<uint16_t>(FLARE_MAX_MS - FLARE_MIN_MS));
        }
        else
        {
            // Random walk, pulled gently toward the middle of the range.
            _flaring = false;
            int pull = ((lo + hi) / 2 - cur) / 4;
            target = cur + signedRandom(rng, _variation) + pull;
            uint32_t minMs = _changeMs / 2 > MIN_STEP_MS ? _changeMs / 2 : MIN_STEP_MS;
            uint32_t span = _changeMs > minMs ? _changeMs - minMs : 0;
            _stepMs = minMs + rng.random16(static_cast<uint16_t>(span > 65535 ? 65535 : span));
        }
        _toLevel = static_cast<uint8_t>(target < lo ? lo : (target > hi ? hi : target));
        _toHue = heatHue(_toLevel, signedRandom(rng, TINT));
    }

    uint16_t _r, _g, _b, _dim;
    uint8_t _brightness, _minLevel, _maxLevel, _variation;
    uint32_t _changeMs;
    uint8_t _flareChance;
    bool _started = false;
    bool _flaring = false;
    uint8_t _level, _toLevel;
    uint8_t _hue, _toHue;
    uint32_t _stepStart = 0, _stepMs = MIN_STEP_MS;
};

inline std::unique_ptr<Effect> createEmbers(const int32_t *params)
{
    return std::unique_ptr<Effect>(new EmbersEffect(params));
}

} // namespace dmxfx
} // namespace core

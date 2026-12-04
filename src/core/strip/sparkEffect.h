#pragma once
// Spark effect: dim grey background with randomly ignited sparks that fade out.
#include <memory>
#include <vector>

#include "effect.h"

namespace core
{
namespace strip
{

inline const ParamDesc kSparkParams[] = {
    {"sparking", "Spark chance", 0, 255, 240},
    {"count", "Max sparks", 1, 60, 30},
    {"fadeFrames", "Fade length (frames)", 1, 32, 4},
    {"minBrightness", "Background brightness", 0, 255, 2},
    {"maxBrightness", "Spark brightness", 0, 255, 255},
};

class SparkEffect : public Effect
{
public:
    SparkEffect(uint16_t length, const int32_t *p)
        : _sparking(static_cast<uint8_t>(p[0])), _fade(static_cast<uint8_t>(p[2])),
          _minV(static_cast<uint8_t>(p[3])), _maxV(static_cast<uint8_t>(p[4])),
          _pos(static_cast<size_t>(p[1]), 0), _progress(static_cast<size_t>(p[1]), 0)
    {
        (void)length;
    }

    void render(Rgb *frame, uint16_t length, Rng &rng) override
    {
        for (uint16_t i = 0; i < length; i++)
            frame[i] = grey(_minV);
        if (length == 0)
            return;
        for (size_t i = 0; i < _pos.size(); i++)
        {
            if (_progress[i] > 0)
            {
                _progress[i]--;
                int v = _minV + _progress[i] * (static_cast<int>(_maxV) - _minV) / _fade;
                v = v < 0 ? 0 : (v > 255 ? 255 : v);
                if (_pos[i] < length)
                    frame[_pos[i]] = grey(static_cast<uint8_t>(v));
            }
        }
        if (rng.random8() < _sparking)
        {
            uint16_t y = rng.random16(length);
            for (size_t i = 0; i < _pos.size(); i++)
            {
                if (_progress[i] == 0)
                // cppcheck-suppress useStlAlgorithm
                {
                    _pos[i] = y;
                    _progress[i] = static_cast<uint8_t>(_fade + 1);
                    break;
                }
            }
        }
    }

private:
    uint8_t _sparking, _fade, _minV, _maxV;
    std::vector<uint16_t> _pos;
    std::vector<uint8_t> _progress;
};

inline std::unique_ptr<Effect> createSpark(uint16_t length, const int32_t *params)
{
    return std::unique_ptr<Effect>(new SparkEffect(length, params));
}

} // namespace strip
} // namespace core

#pragma once
// Fire effect ("hot coal"): flames of varying width heat up / cool down along a sin curve.
// Based on Fire2012 / the legacy Fire effect. Platform-free.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

#include "effect.h"

namespace core
{
namespace strip
{

inline const ParamDesc kFireParams[] = {
    {"sparking", "Flame chance", 0, 255, 40},
    {"flames", "Max flames", 1, 60, 60},
    {"minWidth", "Min flame width", 1, 50, 4},
    {"maxWidth", "Max flame width", 1, 50, 10},
    {"minHeat", "Min heat", 0, 255, 20},
    {"maxHeat", "Max heat", 0, 255, 150},
};

constexpr uint8_t kFireParamCount = static_cast<uint8_t>(sizeof(kFireParams) / sizeof(kFireParams[0]));

class FireEffect : public Effect
{
public:
    static constexpr int ANIMATION_LENGTH = 128;

    FireEffect(uint16_t length, const int32_t *p)
        : _sparking(static_cast<uint8_t>(p[0])), _flames(static_cast<size_t>(p[1])), _heat(length, 0)
    {
        int minW = p[2], maxW = p[3], minH = p[4], maxH = p[5];
        if (minW > maxW)
            std::swap(minW, maxW);
        if (minH > maxH)
            std::swap(minH, maxH);
        _minWidth = static_cast<uint8_t>(minW);
        _maxWidth = static_cast<uint8_t>(maxW);
        _defaultHeat = minH + (maxH - minH) / 2;
    }

    void render(Rgb *frame, uint16_t length, Rng &rng) override
    {
        if (_heat.size() != length)
            _heat.assign(length, 0);
        // Step 1. Default heat everywhere.
        for (size_t i = 0; i < _heat.size(); i++)
            _heat[i] = static_cast<uint8_t>(_defaultHeat);
        // Step 2. Process flames.
        processFlames();
        // Step 3. Randomly ignite a new flame.
        if (length > 0 && rng.random8() < _sparking)
            newFlame(rng);
        // Step 4. Heat -> colour.
        for (uint16_t i = 0; i < length; i++)
            frame[i] = heatColor(_heat[i]);
    }

private:
    struct Flame
    {
        int y = 0;
        uint8_t width = 0;
        int heat = 0;
        uint8_t speed = 0;
        uint8_t progress = 0;
    };

    void setHeatValue(int y, int value)
    {
        if (y >= 0 && y < static_cast<int>(_heat.size()))
        {
            int v = _defaultHeat + value;
            _heat[y] = static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
        }
    }

    void newFlame(Rng &rng)
    {
        (void)rng.random8(_minWidth, _maxWidth); // legacy: unused draw, kept for RNG-sequence fidelity
        for (size_t i = 0; i < _flames.size(); i++)
        {
            if (_flames[i].progress != 0)
                continue;
            int sgn = rng.random8(0, 255) > 127 ? 1 : -1;
            _flames[i].heat = sgn * _defaultHeat;
            _flames[i].width = rng.random8(_minWidth, _maxWidth);
            _flames[i].speed = rng.random8(1, 3);
            // A new flame must not intersect ones in progress; try 5 positions.
            for (int j = 0; j < 5; j++)
            {
                int y = rng.random16(static_cast<uint16_t>(_heat.size()));
                bool intersect = false;
                int thisStart = y - _flames[i].width;
                int thisEnd = y + _flames[i].width;
                for (size_t k = 0; k < _flames.size(); k++)
                {
                    int otherStart = _flames[k].y - _flames[k].width;
                    int otherEnd = _flames[k].y + _flames[k].width;
                    if (_flames[k].progress > 0 && ((thisStart >= otherStart && thisStart <= otherEnd) ||
                                                    (thisEnd >= otherStart && thisEnd <= otherEnd)))
                    {
                        intersect = true;
                        break;
                    }
                }
                if (!intersect)
                {
                    _flames[i].y = y;
                    _flames[i].progress = 1;
                    return;
                }
            }
            return;
        }
    }

    void processFlames()
    {
        for (size_t i = 0; i < _flames.size(); i++)
        {
            Flame &f = _flames[i];
            if (f.progress == 0)
                continue;
            int newHeat = static_cast<int>(static_cast<float>(f.heat) * animation()[f.progress]);
            for (int j = 0; j < f.width; j++)
            {
                int newValue = newHeat - j * newHeat / f.width;
                setHeatValue(f.y + j, newValue);
                setHeatValue(f.y - j, newValue);
            }
            f.progress = static_cast<uint8_t>(f.progress + f.speed);
            if (f.progress >= ANIMATION_LENGTH)
                f.progress = 0;
        }
    }

    uint8_t _sparking;
    uint8_t _minWidth = 1, _maxWidth = 1;
    int _defaultHeat = 0;
    std::vector<Flame> _flames;
    std::vector<uint8_t> _heat;

    // One shared sin table for all Fire instances (built once on first use).
    static const std::array<float, ANIMATION_LENGTH> &animation()
    {
        static const std::array<float, ANIMATION_LENGTH> table = []
        {
            std::array<float, ANIMATION_LENGTH> t{};
            const float step = 2.0f * 3.14159265358979f / ANIMATION_LENGTH;
            for (int i = 0; i < ANIMATION_LENGTH; i++)
                t[i] = std::sin(step * i);
            return t;
        }();
        return table;
    }
};

inline std::unique_ptr<Effect> createFire(uint16_t length, const int32_t *params)
{
    return std::unique_ptr<Effect>(new FireEffect(length, params));
}

} // namespace strip
} // namespace core

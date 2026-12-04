#pragma once
// DMX value -> active LED strip effect state machine. Platform-free.
// Owns the running effect (one at a time) and the shared Rng.
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "color.h"
#include "effect.h"
#include "effectRegistry.h"

namespace core
{
namespace strip
{

class StripController
{
public:
    StripController(uint16_t length, std::vector<StripParam> params, uint32_t seed)
        : _length(length < 1 ? 1 : (length > MAX_STRIP_LEDS ? MAX_STRIP_LEDS : length)),
          _params(std::move(params)), _rng(seed)
    {
    }

    // Same value as current: no-op. Assigned value: fresh effect. Unassigned/0: off.
    void setValue(uint8_t v)
    {
        if (v == _value)
            return;
        _value = v;
        const EffectInfo *info = findEffectByDmxValue(v);
        if (info)
        {
            _lastSelected = v;
            _hasHistory = true;
        }
        start(info);
    }

    uint8_t value() const { return _value; }

    // On -> off (keeps the last selected value); off -> resume the last
    // selected effect, or the lowest-dmxValue registered effect if none was ever selected.
    void flip()
    {
        if (isOn())
        {
            start(nullptr);
            _value = 0;
            return;
        }
        const EffectInfo *next = _hasHistory ? findEffectByDmxValue(_lastSelected) : lowestEffect();
        if (!next)
            return;
        start(next);
        _value = next->dmxValue;
    }

    bool isOn() const { return _effect != nullptr; }
    const EffectInfo *active() const { return _active; }
    const Effect *effect() const { return _effect.get(); }

    void render(Rgb *frame)
    {
        if (_effect)
        {
            _effect->render(frame, _length, _rng);
            return;
        }
        for (uint16_t i = 0; i < _length; i++)
            frame[i] = BLACK;
    }

    uint16_t length() const { return _length; }

private:
    // Destroys the current effect; if info is non-null, creates a fresh one. Does not touch _value.
    void start(const EffectInfo *info)
    {
        _effect.reset();
        _active = info;
        if (!info)
            return;
        int32_t p[MAX_EFFECT_PARAMS];
        resolveParams(*info, _params, p);
        _effect = info->create(_length, p);
    }

    static const EffectInfo *lowestEffect()
    {
        const EffectInfo *best = nullptr;
        for (size_t i = 0; i < effectCount(); i++)
            if (!best || effects()[i].dmxValue < best->dmxValue)
                best = &effects()[i];
        return best;
    }

    uint16_t _length;
    std::vector<StripParam> _params;
    Rng _rng;
    std::unique_ptr<Effect> _effect;
    const EffectInfo *_active = nullptr;
    uint8_t _value = 0;
    uint8_t _lastSelected = 0;
    bool _hasHistory = false;
};

} // namespace strip
} // namespace core

#pragma once
// DMX value -> active DMX effect state machine. Platform-free.
// Same selection semantics as core::strip::StripController (0/unassigned =
// off, same value = no restart, flip resumes the last selection), plus:
// every channel the running effect writes is remembered, and when the effect
// stops (or is replaced) those channels are set back to 0 on the next render.
#include <bitset>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "core/dmxTypes.h"
#include "effect.h"
#include "effectRegistry.h"

namespace core
{
namespace dmxfx
{

class DmxFxController
{
public:
    explicit DmxFxController(std::vector<strip::StripParam> params, uint32_t seed = 1)
        : _params(std::move(params)), _rng(seed)
    {
    }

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

    // Zeroes channels left over from a stopped effect, then renders the
    // running one (if any). The first render after a start is effect time 0.
    void render(uint32_t nowMs, DmxOut &out)
    {
        if (_releasePending)
        {
            _releasePending = false;
            for (uint16_t ch = 1; ch <= DMX_CHANNELS; ch++)
                if (_released.test(ch))
                    out.set(ch, 0);
            _released.reset();
        }
        if (!_effect)
            return;
        if (_startPending)
        {
            _startPending = false;
            _startMs = nowMs;
        }
        Tracking t(out, _touched);
        _effect->render(nowMs - _startMs, t, _rng);
    }

private:
    // Records which channels the effect wrote, then forwards the write.
    class Tracking : public DmxOut
    {
    public:
        Tracking(DmxOut &out, std::bitset<DMX_CHANNELS + 1> &touched) : _out(out), _touched(touched) {}
        void set(uint16_t ch, uint8_t v) override
        {
            if (ch < 1 || ch > DMX_CHANNELS)
                return;
            _touched.set(ch);
            _out.set(ch, v);
        }

    private:
        DmxOut &_out;
        std::bitset<DMX_CHANNELS + 1> &_touched;
    };

    // Stops the current effect (its channels get released on the next
    // render); if info is non-null, creates a fresh one. Leaves _value alone.
    void start(const EffectInfo *info)
    {
        if (_touched.any())
        {
            _released |= _touched;
            _touched.reset();
            _releasePending = true;
        }
        _effect.reset();
        _active = info;
        if (!info)
            return;
        int32_t p[MAX_EFFECT_PARAMS];
        strip::resolveParams(*info, _params, p);
        _effect = info->create(p);
        _startPending = true;
    }

    static const EffectInfo *lowestEffect()
    {
        const EffectInfo *best = nullptr;
        for (size_t i = 0; i < effectCount(); i++)
            if (!best || effects()[i].dmxValue < best->dmxValue)
                best = &effects()[i];
        return best;
    }

    std::vector<strip::StripParam> _params;
    Rng _rng;
    std::unique_ptr<Effect> _effect;
    const EffectInfo *_active = nullptr;
    uint8_t _value = 0;
    uint8_t _lastSelected = 0;
    bool _hasHistory = false;
    bool _startPending = false;
    uint32_t _startMs = 0;
    std::bitset<DMX_CHANNELS + 1> _touched;  // written by the running effect
    std::bitset<DMX_CHANNELS + 1> _released; // to zero on the next render
    bool _releasePending = false;
};

} // namespace dmxfx
} // namespace core

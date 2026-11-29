#pragma once
// DMX effect plugin interface. Platform-free.
//
// A DMX effect drives channels on the physical DMX512 output (the same
// DmxPort/buffer the REPEATER uses) instead of LEDs. Parameters reuse the
// strip effect parameter model (ParamDesc / StripParam / resolveParams), so a
// device's "effects" config and the web UI's settings form work unchanged.
#include <cstdint>
#include <memory>

#include "core/strip/effect.h"

namespace core
{
namespace dmxfx
{

using strip::MAX_EFFECT_PARAMS;
using strip::ParamDesc;
using strip::Rng;

// Where an effect writes. channel is 1..512; out-of-range writes are ignored.
class DmxOut
{
public:
    virtual ~DmxOut() = default;
    virtual void set(uint16_t channel, uint8_t value) = 0;
};

class Effect
{
public:
    virtual ~Effect() = default;
    // Called periodically with the time since the effect started. Writes only
    // the channels the effect owns; time-based, so the render rate doesn't
    // change the effect's timing. rng is the controller's shared generator
    // (seeded by the device), so effects stay deterministic under test.
    virtual void render(uint32_t elapsedMs, DmxOut &out, Rng &rng) = 0;
};

using EffectFactory = std::unique_ptr<Effect> (*)(const int32_t *params);

struct EffectInfo
{
    uint8_t dmxValue; // permanent wire contract - never renumber or reuse
    const char *id;
    const char *name;
    const ParamDesc *params;
    uint8_t paramCount;
    EffectFactory create;
};

} // namespace dmxfx
} // namespace core

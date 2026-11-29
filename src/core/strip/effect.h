#pragma once
// LED strip effect plugin interface + parameter resolution. Platform-free.
// Must not include core/configModel.h (configModel.h includes this for StripParam).
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "color.h"

namespace core
{
namespace strip
{

constexpr uint8_t MAX_EFFECT_PARAMS = 10;

// All effect parameters are integers.
struct ParamDesc
{
    const char *key;
    const char *label;
    int32_t min, max, def;
};

// One stored override of an effect parameter.
struct StripParam
{
    std::string effect;
    std::string key;
    int32_t value = 0;
};

class Effect
{
public:
    virtual ~Effect() = default;
    // Called once per frame; must write all `length` pixels.
    virtual void render(Rgb *frame, uint16_t length, Rng &rng) = 0;
};

using EffectFactory = std::unique_ptr<Effect> (*)(uint16_t length, const int32_t *params);

struct EffectInfo
{
    uint8_t dmxValue;
    const char *id;
    const char *name;
    const ParamDesc *params;
    uint8_t paramCount;
    EffectFactory create;
};

// out[i] = stored value for (e.id, params[i].key) clamped to [min,max], else def.
// Generic over the info struct (needs .id/.params/.paramCount) so DMX effects
// (core/dmxfx) share the same parameter model.
template <typename Info>
inline void resolveParams(const Info &e, const std::vector<StripParam> &stored, int32_t out[MAX_EFFECT_PARAMS])
{
    for (uint8_t i = 0; i < MAX_EFFECT_PARAMS; i++)
        out[i] = 0;
    for (uint8_t i = 0; i < e.paramCount && i < MAX_EFFECT_PARAMS; i++)
    {
        const ParamDesc &d = e.params[i];
        int32_t v = d.def;
        for (const StripParam &p : stored)
        {
            if (p.effect == e.id && p.key == d.key)
            // cppcheck-suppress useStlAlgorithm
            {
                v = p.value < d.min ? d.min : (p.value > d.max ? d.max : p.value);
                break;
            }
        }
        out[i] = v;
    }
}

} // namespace strip
} // namespace core

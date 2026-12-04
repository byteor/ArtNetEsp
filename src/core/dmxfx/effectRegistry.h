#pragma once
// DMX effect registry. dmxValue is a permanent wire contract - never renumber
// or reuse. Add new effects as one line in kEffects, keeping ascending dmxValue
// order. Numbered independently of the LED strip effects (core/strip).
#include <cstddef>
#include <cstring>

#include "blinkEffect.h"
#include "effect.h"
#include "embersEffect.h"

namespace core
{
namespace dmxfx
{

inline const EffectInfo kEffects[] = {
    {1, "blink", "Blink", kBlinkParams, kBlinkParamCount, createBlink},
    {2, "embers", "Embers", kEmbersParams, kEmbersParamCount, createEmbers},
};

inline const EffectInfo *effects() { return kEffects; }
inline size_t effectCount() { return sizeof(kEffects) / sizeof(kEffects[0]); }

inline const EffectInfo *findEffectByDmxValue(uint8_t v)
{
    for (size_t i = 0; i < effectCount(); i++)
        if (kEffects[i].dmxValue == v)
            return &kEffects[i];
    return nullptr;
}

inline const EffectInfo *findEffectById(const char *id)
{
    if (!id)
        return nullptr;
    for (size_t i = 0; i < effectCount(); i++)
        if (std::strcmp(kEffects[i].id, id) == 0)
            return &kEffects[i];
    return nullptr;
}

} // namespace dmxfx
} // namespace core

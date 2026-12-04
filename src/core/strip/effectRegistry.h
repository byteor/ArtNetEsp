#pragma once
// Effect registry. dmxValue is a permanent wire contract - never renumber.
// Add new effects as one line in kEffects, keeping ascending dmxValue order.
#include <cstring>

#include "effect.h"
#include "fireEffect.h"
#include "sparkEffect.h"
#include "wonderEffect.h"

namespace core
{
namespace strip
{

#define STRIP_PARAM_COUNT(a) static_cast<uint8_t>(sizeof(a) / sizeof((a)[0]))

inline const EffectInfo kEffects[] = {
    {1, "fire", "Fire", kFireParams, kFireParamCount, createFire},
    {2, "spark", "Spark", kSparkParams, STRIP_PARAM_COUNT(kSparkParams), createSpark},
    {3, "wonder", "Wonder", kWonderParams, kWonderParamCount, createWonder},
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

} // namespace strip
} // namespace core

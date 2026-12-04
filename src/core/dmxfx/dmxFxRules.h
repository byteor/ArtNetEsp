#pragma once
// Config rules for DMX effect devices. Platform-free.
#include <cstddef>
#include <vector>

#include "core/configModel.h"

namespace core
{
namespace dmxfx
{

// A REPEATER forwards whole Art-Net frames onto the DMX line, so it can't
// share the line with effect output. If any REPEATER is configured, every
// DMX_EFFECT device is disabled (type = Disabled); several DMX_EFFECT devices
// on their own are fine - they share the one DMX buffer/output.
// Returns the number of devices disabled.
inline size_t validateDmxEffects(std::vector<DeviceConfig> &dmx)
{
    bool hasRepeater = false;
    for (const DeviceConfig &d : dmx)
        if (d.type == DmxType::Repeater)
            hasRepeater = true;
    if (!hasRepeater)
        return 0;
    size_t rejected = 0;
    for (DeviceConfig &d : dmx)
        if (d.type == DmxType::DmxEffect)
        {
            d.type = DmxType::Disabled;
            rejected++;
        }
    return rejected;
}

} // namespace dmxfx
} // namespace core

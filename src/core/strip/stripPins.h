#pragma once
// LED strip pin/count rules per chip. Platform-free - natively unit-tested
// (test/test_strippins).
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/configModel.h"

namespace core
{
namespace strip
{

enum class StripChip : uint8_t
{
    Esp8266,
    Esp32,
    Esp32S2,
    Esp32S3
};

// ESP8266 NeoPixelBus DMA/UART methods drive GPIO3 (DMA), GPIO2 (UART1) or GPIO1 (UART0).
inline const uint8_t *allowedStripPins(StripChip chip, size_t &count)
{
    static const uint8_t kEsp8266Pins[] = {3, 2, 1};
    if (chip == StripChip::Esp8266)
    {
        count = sizeof(kEsp8266Pins);
        return kEsp8266Pins;
    }
    count = 0;
    return nullptr; // any valid GPIO
}

inline bool isAllowedStripPin(uint8_t pin, StripChip chip)
{
    if (chip == StripChip::Esp8266)
        return pin >= 1 && pin <= 3;
    return isValidGpio(pin, true);
}

inline uint8_t maxStrips(StripChip chip)
{
    switch (chip)
    {
    case StripChip::Esp8266:
        return 1;
    case StripChip::Esp32:
        return 8;
    case StripChip::Esp32S2:
    case StripChip::Esp32S3:
    default:
        return 4;
    }
}

// Walks dmx in order and disables (type = Disabled) each Strip entry that breaks a rule:
// over the chip's strip limit, pin not allowed, pin equals hw.ledPin/buttonPin, pin equals
// another enabled non-Repeater device's pin (strip-vs-strip: the later strip loses), or
// (ESP8266) GPIO2 while a Repeater is configured (ESPDMX owns UART1 TX = GPIO2).
// Returns the number of strips rejected.
inline size_t validateStrips(std::vector<DeviceConfig> &dmx, const HardwareConfig &hw, StripChip chip)
{
    bool hasRepeater = false;
    for (const DeviceConfig &d : dmx)
        if (d.type == DmxType::Repeater)
            hasRepeater = true;

    size_t rejected = 0;
    uint8_t accepted = 0;
    for (size_t i = 0; i < dmx.size(); i++)
    {
        DeviceConfig &s = dmx[i];
        if (s.type != DmxType::Strip)
            continue;
        bool bad = accepted >= maxStrips(chip) || !isAllowedStripPin(s.pin, chip) || s.pin == hw.ledPin ||
                   s.pin == hw.buttonPin || (chip == StripChip::Esp8266 && s.pin == 2 && hasRepeater);
        for (size_t j = 0; !bad && j < dmx.size(); j++)
        {
            if (j == i)
                continue;
            const DeviceConfig &o = dmx[j];
            if (o.type == DmxType::Disabled || o.type == DmxType::Repeater)
                continue;
            if (o.type == DmxType::Strip && j > i)
                continue; // the later strip is the one rejected
            if (o.pin == s.pin)
                bad = true;
        }
        if (bad)
        {
            s.type = DmxType::Disabled;
            rejected++;
        }
        else
            accepted++;
    }
    return rejected;
}

} // namespace strip
} // namespace core

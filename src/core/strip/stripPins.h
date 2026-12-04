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

// Conservative per-variant output-capable GPIO tables (NeoPixelBus aborts in rmt_config()
// on a pin that cannot drive output, which boot-loops before WiFi/web are up):
//  - ESP32:    0-5, 12-19, 21-23, 25-27, 32-33. Excludes 6-11 (SPI flash), 20/24/28-31
//              (nonexistent) and 34-39 (input-only).
//  - ESP32-S2: 0-21, 33-45. Excludes 22-25 (nonexistent), 26-32 (flash/PSRAM), 46 (input-only).
//  - ESP32-S3: 0-21, 38-48. Excludes 22-25 (nonexistent), 26-32 (flash/PSRAM) and 33-37
//              (octal flash/PSRAM on some modules).
inline bool isStripOutputGpio(uint8_t pin, StripChip chip)
{
    switch (chip)
    {
    case StripChip::Esp32:
        return pin <= 5 || (pin >= 12 && pin <= 19) || (pin >= 21 && pin <= 23) || pin == 25 || pin == 26 ||
               pin == 27 || pin == 32 || pin == 33;
    case StripChip::Esp32S2:
        return pin <= 21 || (pin >= 33 && pin <= 45);
    case StripChip::Esp32S3:
        return pin <= 21 || (pin >= 38 && pin <= 48);
    default:
        return false;
    }
}

inline bool isAllowedStripPin(uint8_t pin, StripChip chip)
{
    if (chip == StripChip::Esp8266)
        return pin >= 1 && pin <= 3;
    return isValidGpio(pin, true) && isStripOutputGpio(pin, chip);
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
// another enabled pin-driving device's pin (strip-vs-strip: the later strip loses), or
// (ESP8266) GPIO2 while a DMX-port device (Repeater/DmxEffect) is configured (ESPDMX owns
// UART1 TX = GPIO2).
// Returns the number of strips rejected.
inline size_t validateStrips(std::vector<DeviceConfig> &dmx, const HardwareConfig &hw, StripChip chip)
{
    bool hasDmxPort = false;
    for (const DeviceConfig &d : dmx)
        if (d.type == DmxType::Repeater || d.type == DmxType::DmxEffect)
            hasDmxPort = true;

    size_t rejected = 0;
    uint8_t accepted = 0;
    for (size_t i = 0; i < dmx.size(); i++)
    {
        DeviceConfig &s = dmx[i];
        if (s.type != DmxType::Strip)
            continue;
        bool bad = accepted >= maxStrips(chip) || !isAllowedStripPin(s.pin, chip) || s.pin == hw.ledPin ||
                   s.pin == hw.buttonPin || (chip == StripChip::Esp8266 && s.pin == 2 && hasDmxPort);
        for (size_t j = 0; !bad && j < dmx.size(); j++)
        {
            if (j == i)
                continue;
            const DeviceConfig &o = dmx[j];
            if (o.type == DmxType::Disabled || o.type == DmxType::Repeater || o.type == DmxType::DmxEffect)
                continue; // no GPIO of their own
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

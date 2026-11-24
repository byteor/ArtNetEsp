#pragma once
// Maps the build target to the core::strip::StripChip used by strip pin validation.
#include <Arduino.h> // exposes CONFIG_IDF_TARGET_* regardless of include order
#include "core/strip/stripPins.h"

inline core::strip::StripChip currentStripChip()
{
#if defined(CONFIG_IDF_TARGET_ESP32S2)
    return core::strip::StripChip::Esp32S2;
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
    return core::strip::StripChip::Esp32S3;
#elif defined(ESP32)
    return core::strip::StripChip::Esp32;
#else
    return core::strip::StripChip::Esp8266;
#endif
}

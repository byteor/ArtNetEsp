#include "boards/features.h"

#if FEATURE_STRIP

#ifndef STRIP_OUTPUT_H
#define STRIP_OUTPUT_H

#include <Arduino.h>
#include <memory>

// Thin abstraction over a NeoPixelBus bus so LedStrip stays free of the
// platform-specific (and heavily templated) NeoPixelBus method types.
class StripOutput
{
public:
    virtual ~StripOutput() = default;
    virtual void begin() = 0;
    virtual void setPixel(uint16_t i, const uint8_t bytes[3]) = 0; // bytes = wire order
    virtual bool canShow() = 0;
    virtual void show() = 0;
};

// ESP8266: pin 3/2/1 -> DMA/UART1/UART0 method, anything else -> nullptr.
// ESP32: next free RMT channel; nullptr once the chip's channels are exhausted.
std::unique_ptr<StripOutput> makeStripOutput(uint8_t pin, uint16_t length);

#endif // STRIP_OUTPUT_H

#endif // FEATURE_STRIP

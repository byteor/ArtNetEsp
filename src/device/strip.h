#include "boards/features.h"

#if FEATURE_STRIP

#ifndef STRIP_H
#define STRIP_H

#include <Arduino.h>
#include <memory>
#include <vector>
#include "device.h"
#include "config.h"
#include "stripOutput.h"
#include "core/strip/stripController.h"
#include "core/strip/color.h"

// Addressable LED strip driven by one DMX channel (effect selector).
// Thin shell over core::strip::StripController; pixels go out via StripOutput.
class LedStrip : public Device
{
protected:
    uint8_t pin;
    core::strip::ColorOrder order;
    core::strip::StripController controller;
    std::vector<core::strip::Rgb> frameBuf;
    std::unique_ptr<StripOutput> output;
    // output->begin() is deferred to the first tick() - see start().
    bool outputStarted = false;
    unsigned long lastFrame = 0;
    // begin() + blank the strip; called once from tick().
    void startOutput();

public:
    LedStrip(uint8_t universe, const art::DeviceConfig &cfg);
    void start() override;
    void stop() override;
    void flip() override;
    bool isEnabled() override;
    uint8_t get(uint16_t ch) override;
    void set(uint16_t ch, uint8_t data) override;
    void tick() override;
    uint16_t channelCount() override { return 1; }
    // NeoPixelBus output (ESP8266 DMA) must not start while WiFi is coming
    // up (heap corruption -> boot loop, see start()). set() still works, so
    // a default preset value is picked up and shown once WiFi is up.
    bool tickBeforeNetwork() override { return false; }
};

#endif // STRIP_H

#endif // FEATURE_STRIP

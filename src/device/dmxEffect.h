#include "../boards/features.h"

#if FEATURE_DMX_PORT

#ifndef DMX_EFFECT_H
#define DMX_EFFECT_H

#include <Arduino.h>

#include "../config.h"
#include "../dmx/dmx.h"
#include "core/dmxfx/dmxFxController.h"
#include "device.h"

// DMX_EFFECT: one Art-Net input channel selects an effect (core/dmxfx), which
// is rendered onto the physical DMX512 output - the same DmxPort singleton and
// buffer the REPEATER uses. Any number of these can share the port, each
// writing only its own effect's channels; a REPEATER on the same board
// disables them all (core::dmxfx::validateDmxEffects, at config load).
class DmxEffectDevice : public Device
{
protected:
    // How often the running effect is rendered (effects are time-based, so
    // this only sets the output's time resolution).
    static const unsigned long RENDER_INTERVAL_MS = 20;

    DmxPort &dmx;
    core::dmxfx::DmxFxController controller;
    unsigned long lastRender = 0;

    // Effect writes -> DmxPort (mutex-protected on ESP32, see dmx32.cpp).
    class PortOut : public core::dmxfx::DmxOut
    {
    public:
        explicit PortOut(DmxPort &port) : _port(port) {}
        void set(uint16_t ch, uint8_t v) override { _port.write(ch, v); }

    private:
        DmxPort &_port;
    };

public:
    DmxEffectDevice(uint8_t universe, const art::DeviceConfig &cfg)
        : dmx(DmxPort::instance()), controller(cfg.effects, micros())
    {
        this->universe = universe;
        this->channel = cfg.channel;
        dmx.init(); // idempotent - shared with other DMX_EFFECT devices
    }

    void flip() override
    {
        controller.flip();
        manualOverride = true;
    }
    bool isEnabled() override { return controller.isOn(); }
    uint8_t get(uint16_t ch) override { return controller.value(); }
    void set(uint16_t ch, uint8_t data) override
    {
        if (ch == channel)
            controller.setValue(data);
    }
    uint16_t channelCount() override { return 1; }

    void tick() override
    {
        if (millis() - lastRender >= RENDER_INTERVAL_MS)
        {
            lastRender = millis();
            PortOut out(dmx);
            controller.render(static_cast<uint32_t>(lastRender), out);
        }
        dmx.refresh();
        Device::tick(); // blackout on DMX silence -> set(channel, 0) -> effect off
    }
};

#endif // DMX_EFFECT_H
#endif // FEATURE_DMX_PORT

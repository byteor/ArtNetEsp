#include "strip.h"

#if FEATURE_STRIP

LedStrip::LedStrip(uint8_t universe, const art::DeviceConfig &cfg)
    : pin(cfg.pin), order(cfg.colorOrder), controller(cfg.length, cfg.effects, micros())
{
    this->universe = universe;
    this->channel = cfg.channel;
    frameBuf.assign(controller.length(), core::strip::BLACK);
}

void LedStrip::start()
{
    output = makeStripOutput(pin, controller.length());
    if (!output)
    {
        LOG(F("Strip: no output available for this pin/channel, strip inert"));
        return;
    }
    output->begin();
    const uint8_t black[3] = {0, 0, 0};
    for (uint16_t i = 0; i < controller.length(); i++)
        output->setPixel(i, black);
    output->show();
    lastFrame = millis();
    frame();
}

void LedStrip::stop()
{
    output.reset();
}

void LedStrip::flip()
{
    controller.flip();
    manualOverride = true;
}

bool LedStrip::isEnabled()
{
    return controller.isOn();
}

uint8_t LedStrip::get(uint16_t ch)
{
    return controller.value();
}

void LedStrip::set(uint16_t ch, uint8_t data)
{
    if (ch == channel)
        controller.setValue(data);
}

void LedStrip::tick()
{
    if (output && millis() - lastFrame >= core::strip::FRAME_INTERVAL_MS && output->canShow())
    {
        lastFrame = millis();
        controller.render(frameBuf.data());
        uint8_t bytes[3];
        for (uint16_t i = 0; i < frameBuf.size(); i++)
        {
            core::strip::applyOrder(order, frameBuf[i], bytes);
            output->setPixel(i, bytes);
        }
        output->show();
    }
    Device::tick();
}

#endif // FEATURE_STRIP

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
    // Don't begin() the output here: App starts devices before WiFi, and on
    // ESP8266 the GPIO3 DMA (I2S/SLC) output running while WiFi initializes
    // the radio corrupts the heap -> Exception (3) in umm_malloc at boot,
    // i.e. a boot loop. tick() only runs from App::loop(), after WiFi is up,
    // so the output is started there instead (same on every chip).
    outputStarted = false;
    lastFrame = millis();
    frame();
}

void LedStrip::startOutput()
{
    output->begin();
    const uint8_t black[3] = {0, 0, 0};
    for (uint16_t i = 0; i < controller.length(); i++)
        output->setPixel(i, black);
    output->show();
    outputStarted = true;
}

void LedStrip::stop()
{
    output.reset();
    outputStarted = false;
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
    if (output && !outputStarted)
        startOutput();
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

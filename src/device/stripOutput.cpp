#include "stripOutput.h"

#if FEATURE_STRIP

#include <NeoPixelBus.h>
#if !defined(ESP8266)
#include <driver/gpio.h>
#endif
#include "platform/stripChip.h"

namespace
{

// All buses use NeoRgbFeature: colour order is applied in software (applyOrder),
// so the bytes handed to setPixel are already in wire order.
template <typename Method>
class NeoOutput : public StripOutput
{
public:
    template <typename... Args>
    explicit NeoOutput(uint16_t length, Args... args) : _bus(length, args...) {}

    void begin() override { _bus.Begin(); }
    void setPixel(uint16_t i, const uint8_t bytes[3]) override
    {
        _bus.SetPixelColor(i, RgbColor(bytes[0], bytes[1], bytes[2]));
    }
    bool canShow() override { return _bus.CanShow(); }
    void show() override { _bus.Show(); }

private:
    NeoPixelBus<NeoRgbFeature, Method> _bus;
};

} // namespace

std::unique_ptr<StripOutput> makeStripOutput(uint8_t pin, uint16_t length)
{
#if defined(ESP8266)
    switch (pin)
    {
    case 3:
        return std::unique_ptr<StripOutput>(new NeoOutput<NeoEsp8266Dma800KbpsMethod>(length));
    case 2:
        return std::unique_ptr<StripOutput>(new NeoOutput<NeoEsp8266Uart1800KbpsMethod>(length));
    case 1:
        return std::unique_ptr<StripOutput>(new NeoOutput<NeoEsp8266Uart0800KbpsMethod>(length));
    default:
        return nullptr;
    }
#else
    // Defense in depth: NeoPixelBus aborts (ESP_ERROR_CHECK) on a pin that cannot drive output.
    if (!GPIO_IS_VALID_OUTPUT_GPIO(pin))
        return nullptr;
    // Strips are created once at boot, so a file-static counter hands out RMT channels.
    static uint8_t nextChannel = 0;
    if (nextChannel >= core::strip::maxStrips(currentStripChip()))
        return nullptr;
    NeoBusChannel ch = static_cast<NeoBusChannel>(nextChannel++);
    return std::unique_ptr<StripOutput>(new NeoOutput<NeoEsp32RmtNWs2812xMethod>(length, pin, ch));
#endif
}

#endif // FEATURE_STRIP

#ifndef NET_ARTNET_SERVICE_H
#define NET_ARTNET_SERVICE_H

#include <ArtnetWiFi.h>
#include "device/device.h"

class ArtnetService
{
private:
    ArtnetWiFiReceiver artnet;
    Device **devices = nullptr;
    uint8_t devicesCount = 0;
    int universe = 0;
    // Last frame received (for GET /dmx-input) and when it arrived.
    uint8_t lastData[512] = {0};
    volatile bool received = false;
    volatile unsigned long lastFrameAt = 0;

public:
    ArtnetService();
    void init(int universe, const String &shortName, const String &longName, Device **dmxDevice, uint8_t devicesCount);
    void loop();
    void stop();

    // Sends a frame to the devices exactly like an incoming Art-Net frame:
    // each device gets the slice for its channel range via onDmx(). With
    // onlyBlackout, devices with blackout disabled are skipped.
    static void dispatch(Device **devices, uint8_t count, uint32_t universe, const uint8_t *data, uint16_t size,
                         bool onlyBlackout = false);

    bool hasReceived() const { return received; }
    unsigned long lastFrameMs() const { return lastFrameAt; }
    // Copy of the last received frame (channel i+1 at [i]); 512 bytes. Read
    // from the web task on ESP32 without a lock - a torn snapshot only means
    // a value from the neighbouring frame, fine for "capture".
    const uint8_t *lastFrame() const { return lastData; }
};

#endif

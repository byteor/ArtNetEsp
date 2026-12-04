#ifndef NET_ARTNET_SERVICE_H
#define NET_ARTNET_SERVICE_H

#include <ArtnetWiFi.h>
#include "device/device.h"
#include "core/artnetCoalescer.h"

class ArtnetService
{
private:
    ArtnetWiFiReceiver artnet;
    Device **devices = nullptr;
    uint8_t devicesCount = 0;
    int universe = 0;
    // Newest received frame (dispatched once per loop pass, also served by
    // GET /dmx-input), when it arrived, and the receive diagnostics.
    core::ArtnetCoalescer coalescer;
    core::ArtnetDrainLimits drainLimits;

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

    bool hasReceived() const { return coalescer.hasReceived(); }
    // When the newest frame was received (not when it was dispatched).
    unsigned long lastFrameMs() const { return coalescer.lastFrameMs(); }
    // Copy of the last received frame (channel i+1 at [i]); 512 bytes. Read
    // from the web task on ESP32 without a lock - a torn snapshot only means
    // a value from the neighbouring frame, fine for "capture".
    const uint8_t *lastFrame() const { return coalescer.frame(); }
    // Receive diagnostics since boot (GET /status): datagrams read, frames
    // for our universe, frames dispatched, frames dropped by coalescing, most
    // datagrams read in one loop pass.
    const core::ArtnetCoalescer &stats() const { return coalescer; }
};

#endif

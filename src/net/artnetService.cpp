#include "net/artnetService.h"

ArtnetService::ArtnetService() {}

// cppcheck-suppress shadowMember  // idiomatic init(): params mirror the members they assign via this->, disambiguated explicitly below
void ArtnetService::init(int universe, const String &shortName, const String &longName, Device **dmxDevice, uint8_t devicesCount)
{
    this->universe = universe;
    devices = dmxDevice;
    this->devicesCount = devicesCount;

    artnet.setArtPollReplyConfigOem(0xFF);     // OemUnknown https://github.com/tobiasebsen/ArtNode/blob/master/src/Art-NetOemCodes.h
    artnet.setArtPollReplyConfigEstaMan(0x00); // ESTA manufacturer code
    artnet.setArtPollReplyConfigStatus1(0x00); // Unknown / Normal
    artnet.setArtPollReplyConfigStatus2(0x08); // sACN capable
    artnet.setArtPollReplyConfigShortName(shortName);
    artnet.setArtPollReplyConfigLongName(longName);

    artnet.begin();

    // Only store the frame here - loop() dispatches the newest one after
    // draining the socket (see core/artnetCoalescer.h).
    artnet.subscribeArtDmxUniverse(universe, [this](const uint8_t *data, uint16_t size, const ArtDmxMetadata &, const ArtNetRemoteInfo &)
                                   { coalescer.onFrame(data, size, static_cast<uint32_t>(millis())); });
}

void ArtnetService::dispatch(Device **devices, uint8_t count, uint32_t universe, const uint8_t *data, uint16_t size,
                             bool onlyBlackout)
{
    for (uint8_t k = 0; k < count; k++)
    {
        Device *device = devices[k];
        if (!device || (onlyBlackout && !device->blackoutEnabled()))
            continue;
        // Slice the frame down to this device's configured channel range.
        // firstChannel() is 1-based DMX channel numbering; `start` is the
        // matching 0-based offset into `data`. If firstChannel() == 0
        // (misconfigured), `start` underflows to a huge value, `start < size`
        // is false, and the device is skipped.
        uint16_t start = device->firstChannel() - 1;
        if (start >= size)
            continue;
        uint16_t available = size - start;
        uint16_t len = device->channelCount() < available ? device->channelCount() : available;
        if (len == 0)
            continue;
        device->onDmx(universe, data + start, len);
    }
}

void ArtnetService::loop()
{
    // Drain everything queued (bounded by packet count and time), so frames
    // can't pile up in the UDP receive queue and go stale. parse() also
    // answers ArtPoll and skips non-Art-Net datagrams; only NoPacket stops.
    const uint16_t read = core::drainPackets([this]()
                                             { return artnet.parse() != art_net::OpCode::NoPacket; },
                                             []()
                                             { return static_cast<uint32_t>(micros()); },
                                             drainLimits);
    coalescer.recordDrain(read);
    uint16_t size = 0;
    if (coalescer.takePending(size))
        dispatch(devices, devicesCount, universe, coalescer.frame(), size);
}

void ArtnetService::stop()
{
    artnet.unsubscribeArtDmxUniverse(this->universe);
}

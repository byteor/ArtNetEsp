#pragma once

// Art-Net receive drain + frame coalescing - platform-free (natively tested
// under [env:native], test/test_artnetcoalescer).
//
// The ArtNet library's parse() reads exactly ONE datagram. Calling it once per
// App::loop() lets the UDP receive queue (lwIP pbufs on ESP8266, the socket
// buffer on ESP32) fill up whenever frames arrive faster than the loop runs,
// so every frame the devices see is stale by (queue depth x loop time) - the
// lag never clears while traffic continues. ArtnetService::loop() therefore
// drains the socket with drainPackets() every pass, and the universe
// callback only stores the frame here (ArtnetCoalescer::onFrame); after the
// drain the newest frame is dispatched once. Older frames are dropped on
// purpose: DMX is state, not events.

#include <cstdint>
#include <cstring>

namespace core
{

struct ArtnetDrainLimits
{
    uint16_t maxPackets = 32; // datagrams per loop pass
    uint32_t budgetUs = 4000; // time per loop pass
};

// Reads datagrams until the socket is empty, `maxPackets` were read, or
// `budgetUs` has elapsed - whichever comes first. At least one read is always
// attempted. `poll()` reads one datagram and returns false when there was
// none; `nowUs()` is a free-running microsecond clock (wrap-safe). Returns the
// number of datagrams read.
template <typename Poll, typename Clock>
uint16_t drainPackets(Poll &&poll, Clock &&nowUs, const ArtnetDrainLimits &limits)
{
    const uint32_t start = nowUs();
    uint16_t n = 0;
    while (n < limits.maxPackets)
    {
        if (!poll())
            break;
        n++;
        if (static_cast<uint32_t>(nowUs() - start) >= limits.budgetUs)
            break;
    }
    return n;
}

class ArtnetCoalescer
{
public:
    static constexpr uint16_t FRAME_SIZE = 512;

    // The universe callback: keeps the newest frame (zero-padded to 512) and
    // marks it pending. Frames shorter than 2 bytes are ignored. Returns
    // whether the frame was accepted.
    bool onFrame(const uint8_t *data, uint16_t size, uint32_t nowMs)
    {
        if (size < 2)
            return false;
        const uint16_t n = size < FRAME_SIZE ? size : FRAME_SIZE;
        std::memcpy(data_, data, n);
        if (n < FRAME_SIZE)
            std::memset(data_ + n, 0, FRAME_SIZE - n);
        size_ = n;
        if (pending_)
            coalesced_++;
        pending_ = true;
        received_ = true;
        lastFrameAt_ = nowMs;
        frames_++;
        return true;
    }

    // After a drain: true (once) if a frame is waiting; `size` is its length.
    // The data is frame().
    bool takePending(uint16_t &size)
    {
        if (!pending_)
            return false;
        pending_ = false;
        size = size_;
        dispatched_++;
        return true;
    }

    // Records one drain pass that read `packets` datagrams (any opcode).
    void recordDrain(uint16_t packets)
    {
        packets_ += packets;
        if (packets > maxDrain_)
            maxDrain_ = packets;
    }

    // Newest received frame, 512 bytes (channel i+1 at [i]).
    const uint8_t *frame() const { return data_; }
    bool hasReceived() const { return received_; }
    // When the newest frame was received (not dispatched).
    uint32_t lastFrameMs() const { return lastFrameAt_; }

    // Diagnostics since boot.
    uint32_t packets() const { return packets_; }       // datagrams read
    uint32_t frames() const { return frames_; }         // ArtDmx frames for our universe
    uint32_t dispatched() const { return dispatched_; } // frames sent to devices
    uint32_t coalesced() const { return coalesced_; }   // frames replaced by a newer one before dispatch
    uint16_t maxDrain() const { return maxDrain_; }     // most datagrams read in one pass

private:
    uint8_t data_[FRAME_SIZE] = {0};
    uint16_t size_ = 0;
    bool pending_ = false;
    bool received_ = false;
    uint32_t lastFrameAt_ = 0;
    uint32_t packets_ = 0;
    uint32_t frames_ = 0;
    uint32_t dispatched_ = 0;
    uint32_t coalesced_ = 0;
    uint16_t maxDrain_ = 0;
};

} // namespace core

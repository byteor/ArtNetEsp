#include <unity.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "core/artnetCoalescer.h"

using core::ArtnetCoalescer;
using core::ArtnetDrainLimits;
using core::drainPackets;

void setUp(void) {}
void tearDown(void) {}

// A fake socket: a queue of frames (one per datagram) plus a fake clock that
// advances by `costUs` per read - stands in for ArtnetService::loop()'s
// artnet.parse() + micros().
struct FakeSocket
{
    std::vector<std::vector<uint8_t>> queue;
    size_t next = 0;
    uint32_t clockUs = 0;
    uint32_t costUs = 100;
    uint32_t reads = 0;
    ArtnetCoalescer *sink = nullptr;

    bool poll()
    {
        if (next >= queue.size())
            return false;
        reads++;
        clockUs += costUs;
        const std::vector<uint8_t> &f = queue[next++];
        if (sink)
            sink->onFrame(f.data(), static_cast<uint16_t>(f.size()), clockUs / 1000);
        return true;
    }
};

static std::vector<uint8_t> frameOf(uint8_t fill, uint16_t size = 512)
{
    return std::vector<uint8_t>(size, fill);
}

// One App::loop() pass: drain, then dispatch the newest frame at most once.
// Returns the number of dispatches (0 or 1) and the dispatched size.
static int pass(FakeSocket &s, ArtnetCoalescer &c, const ArtnetDrainLimits &lim, uint16_t &size,
                const uint8_t **data)
{
    uint16_t n = drainPackets([&]()
                              { return s.poll(); },
                              [&]()
                              { return s.clockUs; },
                              lim);
    c.recordDrain(n);
    if (c.takePending(size))
    {
        *data = c.frame();
        return 1;
    }
    return 0;
}

void test_several_queued_frames_one_dispatch_with_newest(void)
{
    ArtnetCoalescer c;
    FakeSocket s;
    s.sink = &c;
    for (uint8_t v = 1; v <= 5; v++)
        s.queue.push_back(frameOf(v));

    uint16_t size = 0;
    const uint8_t *data = nullptr;
    TEST_ASSERT_EQUAL_INT(1, pass(s, c, ArtnetDrainLimits{}, size, &data));
    TEST_ASSERT_EQUAL_UINT16(512, size);
    TEST_ASSERT_EQUAL_UINT8(5, data[0]);
    TEST_ASSERT_EQUAL_UINT8(5, data[511]);

    TEST_ASSERT_EQUAL_UINT32(5, c.packets());
    TEST_ASSERT_EQUAL_UINT32(5, c.frames());
    TEST_ASSERT_EQUAL_UINT32(1, c.dispatched());
    TEST_ASSERT_EQUAL_UINT32(4, c.coalesced());
    TEST_ASSERT_EQUAL_UINT32(5, c.maxDrain());

    // Nothing new on the next pass -> no second dispatch of the same frame.
    TEST_ASSERT_EQUAL_INT(0, pass(s, c, ArtnetDrainLimits{}, size, &data));
    TEST_ASSERT_EQUAL_UINT32(1, c.dispatched());
}

void test_packet_cap_respected(void)
{
    ArtnetCoalescer c;
    FakeSocket s;
    s.sink = &c;
    s.costUs = 0; // time budget can't trip
    for (int i = 0; i < 50; i++)
        s.queue.push_back(frameOf(static_cast<uint8_t>(i)));

    ArtnetDrainLimits lim;
    lim.maxPackets = 32;
    uint16_t size = 0;
    const uint8_t *data = nullptr;
    TEST_ASSERT_EQUAL_INT(1, pass(s, c, lim, size, &data));
    TEST_ASSERT_EQUAL_UINT32(32, s.reads);
    TEST_ASSERT_EQUAL_UINT8(31, data[0]); // newest of the ones read
    TEST_ASSERT_EQUAL_UINT32(32, c.maxDrain());

    // The rest comes out on the next pass.
    TEST_ASSERT_EQUAL_INT(1, pass(s, c, lim, size, &data));
    TEST_ASSERT_EQUAL_UINT32(50, s.reads);
    TEST_ASSERT_EQUAL_UINT8(49, data[0]);
    TEST_ASSERT_EQUAL_UINT32(32, c.maxDrain()); // max, not last
    TEST_ASSERT_EQUAL_UINT32(2, c.dispatched());
    TEST_ASSERT_EQUAL_UINT32(48, c.coalesced());
}

void test_time_budget_respected(void)
{
    ArtnetCoalescer c;
    FakeSocket s;
    s.sink = &c;
    s.costUs = 1000; // 1 ms per datagram
    for (int i = 0; i < 20; i++)
        s.queue.push_back(frameOf(static_cast<uint8_t>(i)));

    ArtnetDrainLimits lim;
    lim.maxPackets = 32;
    lim.budgetUs = 4000;
    uint16_t size = 0;
    const uint8_t *data = nullptr;
    TEST_ASSERT_EQUAL_INT(1, pass(s, c, lim, size, &data));
    TEST_ASSERT_EQUAL_UINT32(4, s.reads);
    TEST_ASSERT_EQUAL_UINT8(3, data[0]);
}

void test_time_budget_survives_clock_wrap(void)
{
    ArtnetCoalescer c;
    FakeSocket s;
    s.sink = &c;
    s.clockUs = 0xFFFFFFFFu - 1500; // wraps after 2 reads
    s.costUs = 1000;
    for (int i = 0; i < 20; i++)
        s.queue.push_back(frameOf(static_cast<uint8_t>(i)));

    ArtnetDrainLimits lim;
    lim.budgetUs = 4000;
    uint16_t size = 0;
    const uint8_t *data = nullptr;
    pass(s, c, lim, size, &data);
    TEST_ASSERT_EQUAL_UINT32(4, s.reads);
}

void test_always_reads_at_least_one_packet(void)
{
    ArtnetCoalescer c;
    FakeSocket s;
    s.sink = &c;
    s.costUs = 10000; // one read alone blows the budget
    s.queue.push_back(frameOf(7));
    s.queue.push_back(frameOf(8));

    uint16_t size = 0;
    const uint8_t *data = nullptr;
    TEST_ASSERT_EQUAL_INT(1, pass(s, c, ArtnetDrainLimits{}, size, &data));
    TEST_ASSERT_EQUAL_UINT32(1, s.reads);
    TEST_ASSERT_EQUAL_UINT8(7, data[0]);
}

void test_no_frame_no_dispatch(void)
{
    ArtnetCoalescer c;
    FakeSocket s;
    s.sink = &c;
    uint16_t size = 0;
    const uint8_t *data = nullptr;
    TEST_ASSERT_EQUAL_INT(0, pass(s, c, ArtnetDrainLimits{}, size, &data));
    TEST_ASSERT_FALSE(c.hasReceived());
    TEST_ASSERT_EQUAL_UINT32(0, c.packets());
    TEST_ASSERT_EQUAL_UINT32(0, c.dispatched());
    TEST_ASSERT_EQUAL_UINT32(0, c.maxDrain());
}

void test_non_dmx_packets_drain_but_dont_dispatch(void)
{
    // ArtPoll / other-universe packets: read (counted) but never reach the
    // coalescer's frame callback.
    ArtnetCoalescer c;
    FakeSocket s; // no sink: datagrams aren't frames for our universe
    s.queue.push_back(frameOf(1));
    s.queue.push_back(frameOf(2));
    uint16_t size = 0;
    const uint8_t *data = nullptr;
    TEST_ASSERT_EQUAL_INT(0, pass(s, c, ArtnetDrainLimits{}, size, &data));
    TEST_ASSERT_EQUAL_UINT32(2, c.packets());
    TEST_ASSERT_EQUAL_UINT32(0, c.frames());
    TEST_ASSERT_EQUAL_UINT32(2, c.maxDrain());
}

void test_size_below_two_ignored(void)
{
    ArtnetCoalescer c;
    uint8_t one[1] = {99};
    TEST_ASSERT_FALSE(c.onFrame(one, 1, 10));
    TEST_ASSERT_FALSE(c.onFrame(one, 0, 10));
    uint16_t size = 0;
    TEST_ASSERT_FALSE(c.takePending(size));
    TEST_ASSERT_FALSE(c.hasReceived());
    TEST_ASSERT_EQUAL_UINT32(0, c.lastFrameMs());
    TEST_ASSERT_EQUAL_UINT32(0, c.frames());
    TEST_ASSERT_EQUAL_UINT8(0, c.frame()[0]);

    // A short frame after a real one keeps the real one pending.
    uint8_t two[2] = {5, 6};
    TEST_ASSERT_TRUE(c.onFrame(two, 2, 20));
    TEST_ASSERT_FALSE(c.onFrame(one, 1, 30));
    TEST_ASSERT_TRUE(c.takePending(size));
    TEST_ASSERT_EQUAL_UINT16(2, size);
    TEST_ASSERT_EQUAL_UINT32(20, c.lastFrameMs());
}

void test_short_frame_zero_pads(void)
{
    ArtnetCoalescer c;
    std::vector<uint8_t> full = frameOf(0xAA);
    c.onFrame(full.data(), 512, 1);
    uint8_t shortFrame[4] = {1, 2, 3, 4};
    c.onFrame(shortFrame, 4, 2);

    uint16_t size = 0;
    TEST_ASSERT_TRUE(c.takePending(size));
    TEST_ASSERT_EQUAL_UINT16(4, size); // dispatched with the frame's own size
    const uint8_t *f = c.frame();
    TEST_ASSERT_EQUAL_UINT8(1, f[0]);
    TEST_ASSERT_EQUAL_UINT8(4, f[3]);
    for (int i = 4; i < 512; i++)
        TEST_ASSERT_EQUAL_UINT8(0, f[i]); // no leftovers from the 0xAA frame
}

void test_oversized_frame_clamped(void)
{
    ArtnetCoalescer c;
    std::vector<uint8_t> big(600, 3);
    TEST_ASSERT_TRUE(c.onFrame(big.data(), 600, 1));
    uint16_t size = 0;
    TEST_ASSERT_TRUE(c.takePending(size));
    TEST_ASSERT_EQUAL_UINT16(512, size);
}

void test_last_frame_time_is_receive_time(void)
{
    ArtnetCoalescer c;
    uint8_t f[2] = {1, 2};
    c.onFrame(f, 2, 100);
    c.onFrame(f, 2, 140);
    TEST_ASSERT_TRUE(c.hasReceived());
    TEST_ASSERT_EQUAL_UINT32(140, c.lastFrameMs()); // newest receive, before any dispatch
    uint16_t size = 0;
    c.takePending(size);
    TEST_ASSERT_EQUAL_UINT32(140, c.lastFrameMs()); // dispatch doesn't touch it
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_several_queued_frames_one_dispatch_with_newest);
    RUN_TEST(test_packet_cap_respected);
    RUN_TEST(test_time_budget_respected);
    RUN_TEST(test_time_budget_survives_clock_wrap);
    RUN_TEST(test_always_reads_at_least_one_packet);
    RUN_TEST(test_no_frame_no_dispatch);
    RUN_TEST(test_non_dmx_packets_drain_but_dont_dispatch);
    RUN_TEST(test_size_below_two_ignored);
    RUN_TEST(test_short_frame_zero_pads);
    RUN_TEST(test_oversized_frame_clamped);
    RUN_TEST(test_last_frame_time_is_receive_time);
    return UNITY_END();
}

#pragma once
// When to apply the default DMX preset (dmxPreset.h). Platform-free: time and
// Art-Net state are passed in.
//
// The preset is active while a preset exists AND Art-Net is silent: from boot
// until the first frame arrives (including while WiFi is still connecting),
// and again once no frame has arrived for the silence timeout. Live Art-Net
// takes over with the next frame. update() reports when the preset must be
// (re)sent to the devices: on entering the active state, and when the preset
// changes while active.
#include <cstdint>

namespace core
{

class PresetFallback
{
public:
    explicit PresetFallback(uint32_t timeoutMs) : _timeoutMs(timeoutMs) {}

    // Call when the stored preset changed (saved/cleared via the API).
    void presetChanged() { _changed = true; }

    // received: any Art-Net frame since boot; lastFrameMs: when the last one
    // arrived. Returns true when the preset should be sent now.
    bool update(uint32_t nowMs, bool hasPreset, bool received, uint32_t lastFrameMs)
    {
        const bool silent = !received || nowMs - lastFrameMs >= _timeoutMs;
        const bool want = hasPreset && silent;
        const bool send = want && (!_active || _changed);
        _active = want;
        _changed = false;
        _received = received;
        return send;
    }

    bool active() const { return _active; }

    // Before the first Art-Net frame every device gets the preset (none has a
    // console value to hold yet). After that, only devices with "blackout"
    // enabled do - the preset replaces their blackout; the others keep
    // holding their last value, as they always have.
    bool applyToAllDevices() const { return !_received; }

private:
    uint32_t _timeoutMs;
    bool _active = false;
    bool _changed = false;
    bool _received = false;
};

} // namespace core

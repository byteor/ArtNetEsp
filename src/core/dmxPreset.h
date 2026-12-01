#pragma once
// Default DMX preset: a sparse map of DMX channel (1..512) -> value (0..255),
// fed to the devices as if a console had sent it whenever no Art-Net is coming
// in (see presetFallback.h). Channels not listed are 0. Platform-free and
// header-only (natively tested under [env:native], test/test_dmxpreset).
//
// Wire format (GET/POST /preset, /config/preset.json): {"1": 33, "2": 11}.
#include <ArduinoJson.h>

#include <array>
#include <bitset>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "dmxTypes.h"

namespace core
{

class DmxPreset
{
public:
    // Parses {"<channel>": <value>, ...}. On any invalid entry returns false,
    // sets err, and leaves *this unchanged. {} is valid (an empty preset).
    bool fromJson(JsonVariantConst json, std::string &err)
    {
        if (!json.is<JsonObjectConst>())
        {
            err = "preset must be a JSON object of \"channel\": value";
            return false;
        }
        DmxPreset next;
        for (JsonPairConst kv : json.as<JsonObjectConst>())
        {
            const char *key = kv.key().c_str();
            uint16_t ch = parseChannel(key);
            if (!ch)
            {
                err = std::string("invalid channel \"") + key + "\" (must be 1-" + std::to_string(DMX_CHANNELS) + ")";
                return false;
            }
            JsonVariantConst v = kv.value();
            // Integers 0-255 only (rejects strings, floats, null, bools).
            if (!v.is<int>() || v.as<int>() < 0 || v.as<int>() > 255)
            {
                err = std::string("invalid value for channel ") + key + " (must be an integer 0-255)";
                return false;
            }
            next.set(ch, static_cast<uint8_t>(v.as<int>()));
        }
        *this = next;
        return true;
    }

    // Writes the listed channels, ascending.
    void toJson(JsonObject obj) const
    {
        char key[4];
        for (uint16_t ch = 1; ch <= DMX_CHANNELS; ch++)
            if (_listed.test(ch - 1))
            {
                std::snprintf(key, sizeof(key), "%u", static_cast<unsigned>(ch));
                obj[key] = _values[ch - 1];
            }
    }

    void set(uint16_t ch, uint8_t value)
    {
        if (ch < 1 || ch > DMX_CHANNELS)
            return;
        _values[ch - 1] = value;
        _listed.set(ch - 1);
    }
    bool has(uint16_t ch) const { return ch >= 1 && ch <= DMX_CHANNELS && _listed.test(ch - 1); }
    uint8_t value(uint16_t ch) const { return has(ch) ? _values[ch - 1] : 0; }
    size_t size() const { return _listed.count(); }
    bool empty() const { return _listed.none(); }
    void clear()
    {
        _values.fill(0);
        _listed.reset();
    }

    // A full 512-channel frame: frame[i] is channel i+1; unlisted channels 0.
    void fill(uint8_t *frame) const { std::memcpy(frame, _values.data(), DMX_CHANNELS); }
    // The same full frame, without copying (DMX_CHANNELS bytes).
    const uint8_t *frame() const { return _values.data(); }

private:
    // "1".."512", digits only (no sign, spaces or leading zeros) -> channel,
    // anything else -> 0.
    static uint16_t parseChannel(const char *s)
    {
        if (!s || !*s || s[0] == '0')
            return 0;
        uint32_t n = 0;
        for (const char *p = s; *p; p++)
        {
            if (*p < '0' || *p > '9' || p - s >= 3)
                return 0;
            n = n * 10 + static_cast<uint32_t>(*p - '0');
        }
        return n >= 1 && n <= DMX_CHANNELS ? static_cast<uint16_t>(n) : 0;
    }

    std::array<uint8_t, DMX_CHANNELS> _values{}; // unlisted entries stay 0
    std::bitset<DMX_CHANNELS> _listed;
};

} // namespace core

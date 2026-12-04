#ifndef PRESET_STORE_H
#define PRESET_STORE_H

#include <Arduino.h>
#include <ArduinoJson.h>

#include <atomic>
#include <memory>
#include <string>

#include "core/dmxPreset.h"

#ifdef ESP32
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#endif

// The default DMX preset (core::DmxPreset), persisted to /config/preset.json.
//
// POST /preset runs in the async web context (the async_tcp task on ESP32),
// so - like Config's B11 staging - stage() only validates and parks the new
// preset; applyPending() on the main loop swaps it in and writes the file.
// get()/toJson() lock against that swap on ESP32.
class PresetStore
{
public:
    static constexpr const char *FILE_PATH = "/config/preset.json";

    PresetStore();

    // Reads FILE_PATH at boot; a missing file is an empty preset, an invalid
    // one is logged and ignored.
    void load();

    // Web context: validates json and stages it. false + err if invalid.
    bool stage(JsonVariantConst json, std::string &err);

    // Main loop: applies a staged preset (saves or, if empty, removes the
    // file). Returns true if the preset changed.
    bool applyPending();

    // Main loop only (no lock needed: the main loop is the only writer).
    const core::DmxPreset &preset() const { return _preset; }

    // Any context.
    void toJson(JsonObject obj);
    size_t size();

    // Whether the preset is currently driving the devices (set by App).
    void setActive(bool active) { _active.store(active); }
    bool active() const { return _active.load(); }

private:
    void lock();
    void unlock();
    bool save();

    core::DmxPreset _preset;
    std::unique_ptr<core::DmxPreset> _pending; // heap, only while staged; guarded by the lock
    std::atomic<bool> _active{false};
#ifdef ESP32
    SemaphoreHandle_t _mutex = nullptr;
#endif
};

#endif // PRESET_STORE_H

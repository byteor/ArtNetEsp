#include "presetStore.h"

#include "hw/logger.h"
#include "platform/filesystem.h"

PresetStore::PresetStore()
#ifdef ESP32
    : _mutex(xSemaphoreCreateMutex())
#endif
{
}

void PresetStore::lock()
{
#ifdef ESP32
    xSemaphoreTake(_mutex, portMAX_DELAY);
#endif
}

void PresetStore::unlock()
{
#ifdef ESP32
    xSemaphoreGive(_mutex);
#endif
}

void PresetStore::load()
{
    if (!ESP_FS.exists(FILE_PATH))
    {
        LOG(F("No default DMX preset"));
        return;
    }
    File file = ESP_FS.open(FILE_PATH, "r");
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, file);
    file.close();
    std::string err;
    core::DmxPreset loaded;
    if (error || !loaded.fromJson(doc.as<JsonVariantConst>(), err))
    {
        LOG(F("Default DMX preset file is invalid - ignored"));
        return;
    }
    lock();
    _preset = loaded;
    unlock();
    LOG("Default DMX preset: " + String(static_cast<unsigned>(loaded.size())) + " channels");
}

bool PresetStore::stage(JsonVariantConst json, std::string &err)
{
    std::unique_ptr<core::DmxPreset> next(new core::DmxPreset());
    if (!next->fromJson(json, err))
        return false;
    lock();
    _pending = std::move(next);
    unlock();
    return true;
}

bool PresetStore::applyPending()
{
    lock();
    std::unique_ptr<core::DmxPreset> next = std::move(_pending);
    if (next)
        _preset = *next;
    unlock();
    if (!next)
        return false;
    save();
    LOG("Default DMX preset updated: " + String(static_cast<unsigned>(_preset.size())) + " channels");
    return true;
}

bool PresetStore::save()
{
    if (_preset.empty())
    {
        if (ESP_FS.exists(FILE_PATH))
            ESP_FS.remove(FILE_PATH);
        return true;
    }
    JsonDocument doc;
    _preset.toJson(doc.to<JsonObject>());
    // Temp file + rename, like Config::save() (atomic on LittleFS).
    const String tmp = String(FILE_PATH) + ".new";
    File file = ESP_FS.open(tmp, "w");
    if (!file)
    {
        LOG(F("Failed to create preset file"));
        return false;
    }
    size_t written = serializeJson(doc, file);
    file.close();
    if (written == 0)
    {
        ESP_FS.remove(tmp);
        LOG(F("Failed to write preset file"));
        return false;
    }
    if (!ESP_FS.rename(tmp, FILE_PATH))
    {
        ESP_FS.remove(FILE_PATH);
        if (!ESP_FS.rename(tmp, FILE_PATH))
        {
            LOG(F("Failed to move preset file into place"));
            return false;
        }
    }
    return true;
}

void PresetStore::toJson(JsonObject obj)
{
    lock();
    _preset.toJson(obj);
    unlock();
}

size_t PresetStore::size()
{
    lock();
    size_t n = _preset.size();
    unlock();
    return n;
}

#include "net/webApi.h"

#include <AsyncJson.h>
#include <Ticker.h>

#include "Version.h"
#include "boards/board.h"
#include "boards/features.h"
#include "hw/logger.h"
#if FEATURE_STRIP
#include "core/strip/effectRegistry.h"
#include "core/strip/stripPins.h"
#include "platform/stripChip.h"
#endif
#if FEATURE_DMX_PORT
#include "core/dmxfx/effectRegistry.h"
#include "dmx/dmx.h"
#endif

namespace webApi
{

// Effect discovery list (shared shape for strip_effects and dmx_effects):
// [{value, id, name, params: [{key, label, min, max, default}]}].
template <typename Info>
static void effectsToJson(JsonArray fx, const Info *list, size_t count)
{
    for (size_t i = 0; i < count; i++)
    {
        JsonObject e = fx.add<JsonObject>();
        e["value"] = list[i].dmxValue;
        e["id"] = list[i].id;
        e["name"] = list[i].name;
        JsonArray params = e["params"].to<JsonArray>();
        for (uint8_t j = 0; j < list[i].paramCount; j++)
        {
            JsonObject p = params.add<JsonObject>();
            p["key"] = list[i].params[j].key;
            p["label"] = list[i].params[j].label;
            p["min"] = list[i].params[j].min;
            p["max"] = list[i].params[j].max;
            p["default"] = list[i].params[j].def;
        }
    }
}

namespace
{
Ticker apiTicker;
PresetStore *presetStore = nullptr;           // set in setup(), for fillInfo()
const ArtnetService *artnetService = nullptr; // set in setup(), for fillInfo()

void sendJson(AsyncWebServerRequest *request, int code, JsonDocument &doc)
{
    String json;
    serializeJson(doc, json);
    request->send(request->beginResponse(code, "application/json", json));
}

void restart()
{
    ESP.restart();
}

void disconnectAndRestart(Connect *cn)
{
    cn->reset();
    ESP.restart();
}

// Optional HTTP basic-auth (config.hardware.authEnabled), guarding mutating
// routes (POST /config, /reboot, /reset-wifi) and, separately, ElegantOTA's
// /update via ElegantOTA.setAuth() (see app/app.cpp). GET routes (/config,
// /status, /heap, static /www/) stay unauthenticated - read-only, theater LAN.
// Returns true if the request may proceed; otherwise sends the 401 challenge.
bool checkAuth(AsyncWebServerRequest *request, const art::Config &config)
{
    if (!config.hardware.authEnabled)
        return true;
    if (request->authenticate(config.hardware.authUser.c_str(), config.hardware.authPass.c_str()))
        return true;
    request->requestAuthentication();
    return false;
}

// S3: DNS-rebinding / CSRF guard. Cross-origin browser requests (a hostile
// web page POSTing to us, or any request after DNS rebinding) carry the
// attacker's name in the Host header - accept only our own identities:
// the device IP, the configured hostname, or "<host>.<suffix>" (mDNS
// ".local", router-assigned names like ".lan"). An empty Host header
// (plain HTTP/1.0 tools) is allowed - browsers always send one.
bool hostAllowed(AsyncWebServerRequest *request, const String &configuredHost)
{
    String host = request->host();
    if (host.length() == 0)
        return true;
    int colon = host.indexOf(':');
    if (colon >= 0)
        host = host.substring(0, colon);
    if (host == WiFi.localIP().toString())
        return true;
    if (configuredHost.length() == 0)
        return false;
    if (host.equalsIgnoreCase(configuredHost))
        return true;
    String prefix = configuredHost + ".";
    if (host.length() <= prefix.length() ||
        !host.substring(0, prefix.length()).equalsIgnoreCase(prefix))
        return false;
    // Only a single trailing label is allowed (host.local, host.lan) - a
    // second dot (host.attacker.com) would let an attacker who knows the
    // mDNS/NetBIOS-broadcast hostname defeat the DNS-rebinding guard.
    String suffix = host.substring(prefix.length());
    return suffix.length() > 0 && suffix.indexOf('.') < 0;
}

// Runtime WiFi/build/chip identity - never part of the persisted config
// (§1.2.9 layering fix), populated fresh on every request. Shared by
// GET /config (nested under "info", for back-compat) and GET /status (the
// object itself).
void fillInfo(JsonObject info)
{
    info["id"] = CHIP_ID;
    info["chip"] = CHIP_ARC;
    info["version"] = VERSION;
    info["built"] = BUILD_TIMESTAMP;
    info["max_dmx_devices"] = MAX_DMX_DEVICES;
    info["ssid"] = WiFi.SSID();
    info["rssi"] = WiFi.RSSI();
    info["uptime"] = millis();
    if (presetStore)
    {
        info["preset_channels"] = presetStore->size();
        info["preset_active"] = presetStore->active();
    }
    info["free_heap"] = ESP.getFreeHeap();
    if (artnetService)
    {
        // Additive (contract 2.4.0): Art-Net receive diagnostics since boot.
        // Read from the web task without a lock - each counter is a single
        // aligned word, at worst one increment behind.
        const core::ArtnetCoalescer &st = artnetService->stats();
        info["artnet_packets"] = st.packets();
        info["artnet_frames"] = st.frames();
        info["artnet_dispatched"] = st.dispatched();
        info["artnet_coalesced"] = st.coalesced();
        info["artnet_max_drain"] = st.maxDrain();
    }
#if FEATURE_DMX_PORT
    // Additive (contract 2.0.0): DmxPort writes dropped on mutex timeout -
    // makes Gotcha #5's silent-drop behavior observable.
    info["dmx_dropped_writes"] = DmxPort::instance().getDroppedWrites();
    // Additive (contract 2.2.0): DMX_EFFECT discovery, same shape as strip_effects.
    effectsToJson(info["dmx_effects"].to<JsonArray>(), core::dmxfx::effects(), core::dmxfx::effectCount());
#endif
#if FEATURE_STRIP
    // Additive (contract 2.1.0): LED-strip discovery so the web UI can render
    // effect settings from what the firmware actually supports.
    {
        effectsToJson(info["strip_effects"].to<JsonArray>(), core::strip::effects(), core::strip::effectCount());
        size_t pinCount = 0;
        const uint8_t *pins = core::strip::allowedStripPins(currentStripChip(), pinCount);
        if (pins && pinCount)
        {
            JsonArray sp = info["strip_pins"].to<JsonArray>();
            for (size_t i = 0; i < pinCount; i++)
                sp.add(pins[i]);
        }
        info["max_strips"] = core::strip::maxStrips(currentStripChip());
    }
#endif
    // Whether ElegantOTA's /update endpoint is compiled in (stripped on the
    // sonoff envs via DISABLE_OTA, from boards/board.h). Lets the web UI hide
    // its OTA link on boards that don't have it.
#ifdef DISABLE_OTA
    info["ota"] = false;
#else
    info["ota"] = true;
#endif
}
} // namespace

void setup(AsyncWebServer *server, art::Config &config, Connect *connect, PresetStore &preset, ArtnetService &artnet)
{
    presetStore = &preset;
    artnetService = &artnet;

    // Runs before every handler on this server - including ElegantOTA's
    // /update, which app.cpp registered on the same server instance.
    server->addMiddleware([&config](AsyncWebServerRequest *request, ArMiddlewareNext next)
                          {
        if (!hostAllowed(request, config.host))
        {
            request->send(403, "text/plain", "Forbidden: unrecognized Host header");
            return;
        }
        next(); });

    server->on("/heap", HTTP_GET, [](AsyncWebServerRequest *request)
               { request->send(200, "text/plain", String(ESP.getFreeHeap())); });

    server->serveStatic("/", ESP_FS, "/www/").setDefaultFile("index.html");

    server->on("/config", HTTP_GET, [&](AsyncWebServerRequest *request)
               {
                    LOG("GET /config");
                    JsonDocument doc;
                    config.toJson(doc, /*includeSecrets=*/false);
                    fillInfo(doc["info"].to<JsonObject>());
                    String json;
                    serializeJson(doc, json);
                    AsyncWebServerResponse *response = request->beginResponse(200, "application/json", json);
                    request->send(response); });

    // GET /status: a lightweight poll endpoint with the runtime "info" fields
    // (no dmx[]/wifi[] arrays) plus the _needReboot flag, so the web UI's
    // periodic poll can clear its "reboot required" banner once the device has
    // actually rebooted (_dirty resets to false on boot).
    server->on("/status", HTTP_GET, [&config](AsyncWebServerRequest *request)
               {
                    LOG("GET /status");
                    JsonDocument doc;
                    fillInfo(doc.to<JsonObject>());
                    doc["_needReboot"] = config.needsReboot();
                    String json;
                    serializeJson(doc, json);
                    AsyncWebServerResponse *response = request->beginResponse(200, "application/json", json);
                    request->send(response); });

    // POST /config
    AsyncCallbackJsonWebHandler *handler = new AsyncCallbackJsonWebHandler("/config", [&](AsyncWebServerRequest *request, const JsonVariant &json)
                                                                           {
        LOG("PUT /config");

        if (!checkAuth(request, config))
            return;

        // B11: this lambda runs in the async_tcp task on ESP32, while loop()
        // (main task) concurrently reads config.dmx (device handle(), button
        // handler, StatusDisplay). Stage the JSON here and let loop() call
        // applyPendingUpdate(), so update()/cleanupDmx()/save() run
        // single-threaded on the same task as those readers.
        AsyncWebServerResponse *response;
        if (config.stageUpdate(json))
        {
            response = request->beginResponse(202, "application/json", "{\"status\":\"pending\"}");
        }
        else
        {
            response = request->beginResponse(413, "application/json", "{\"error\":\"update too large\"}");
        }
        request->send(response); });

    // POST /reboot
    server->on("/reboot", HTTP_POST, [&](AsyncWebServerRequest *request)
               {
        LOG("POST /reboot");

        if (!checkAuth(request, config))
            return;

        AsyncWebServerResponse *response = request->beginResponse(200, "application/json", "{\"reboot\":\"OK\"}");
        request->send(response);
        apiTicker.once_ms(200, restart); });

    // POST /reset-wifi
    server->on("/reset-wifi", HTTP_POST, [&, connect](AsyncWebServerRequest *request)
               {
        LOG("POST /reset-wifi");

        if (!checkAuth(request, config))
            return;

        AsyncWebServerResponse *response = request->beginResponse(200, "application/json", "{\"reset\":\"OK\"}");
        request->send(response);
        apiTicker.once_ms(200, disconnectAndRestart, connect); });

    // GET /preset: the default DMX preset, {"<channel>": value, ...} ({} = none).
    server->on("/preset", HTTP_GET, [&preset](AsyncWebServerRequest *request)
               {
        LOG("GET /preset");
        JsonDocument doc;
        preset.toJson(doc.to<JsonObject>());
        sendJson(request, 200, doc); });

    // POST /preset: replace the whole preset ({} clears it). Validated here,
    // applied + saved on the main loop (like POST /config); takes effect
    // without a reboot. 202 {"status":"pending"} / 400 {"error": "..."}.
    AsyncCallbackJsonWebHandler *presetHandler = new AsyncCallbackJsonWebHandler("/preset", [&](AsyncWebServerRequest *request, const JsonVariant &json)
                                                                                 {
        LOG("POST /preset");
        if (!checkAuth(request, config))
            return;
        std::string err;
        JsonDocument doc;
        if (preset.stage(json, err))
        {
            doc["status"] = "pending";
            sendJson(request, 202, doc);
        }
        else
        {
            doc["error"] = err.c_str();
            sendJson(request, 400, doc);
        } });

    // GET /dmx-input: the last Art-Net frame received on the node's universe
    // (non-zero channels only), for the web UI's "capture as preset".
    server->on("/dmx-input", HTTP_GET, [&artnet](AsyncWebServerRequest *request)
               {
        LOG("GET /dmx-input");
        JsonDocument doc;
        doc["received"] = artnet.hasReceived();
        doc["age_ms"] = artnet.hasReceived() ? millis() - artnet.lastFrameMs() : 0;
        JsonObject values = doc["values"].to<JsonObject>();
        const uint8_t *frame = artnet.lastFrame();
        char key[4];
        for (uint16_t i = 0; i < 512; i++)
            if (frame[i])
            {
                snprintf(key, sizeof(key), "%u", static_cast<unsigned>(i + 1));
                values[key] = frame[i];
            }
        sendJson(request, 200, doc); });

    server->onNotFound([](AsyncWebServerRequest *request)
                       { request->send(404, "text/plain", "Not found"); });

    server->addHandler(handler);
    server->addHandler(presetHandler);
}

} // namespace webApi

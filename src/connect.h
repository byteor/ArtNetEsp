#ifndef CONNECT_H
#define CONNECT_H

#include "platform/filesystem.h"

#include <ESPAsyncWebServer.h>
#include <DNSServer.h>

#ifdef ESP32
#include <WiFi.h>
#else
#include <ESP8266WiFi.h>
#endif

#include "hw/logger.h"
#include "hw/statusLed.h"

#include <atomic>
#include <functional>
#ifdef ESP32
#include <mutex>
#endif

class Connect
{
protected:
    AsyncWebServer *server = nullptr;
    DNSServer *dns = nullptr;
    StatusLed *status = nullptr;

    static const unsigned long REFRESH_INTERVAL = 1000; // ms
    // Cold-boot: how long to wait for WiFi.begin() (NVS-saved credentials)
    // before giving up and opening the setup portal.
    static const unsigned long STA_CONNECT_TIMEOUT_MS = 10000;
    // Portal: how long to wait for newly-submitted credentials to connect
    // before rebooting (and re-opening the portal if they were wrong).
    static const unsigned long PORTAL_CONNECT_TIMEOUT_MS = 15000;
    // ESP8266, saved network unreachable at boot: how often connect()'s
    // retry-forever loop re-issues WiFi.begin() on top of the SDK's own retries.
    static const unsigned long STA_RETRY_INTERVAL_MS = 30000;

    // Written by reset() and checked by connect() on the next boot - forces
    // the setup portal even if the WiFi stack's NVS-saved credentials are
    // still (or again) connectable. This sidesteps relying on
    // WiFi.disconnect(true, true)'s NVS-erase completing before ESP.restart()
    // (B29) - a filesystem write/close is synchronous, unlike that erase.
    static constexpr const char *FORCE_PORTAL_PATH = "/force_portal.flag";

    // Styled captive-portal page, flashed to LittleFS via `pio run -t uploadfs`
    // (data/www/portal.html). portalPage() reads it and substitutes the
    // {{HOST}}/{{VERSION}}/{{IP}}/{{NETWORKS}} placeholders; if it's missing
    // (firmware flashed without uploadfs), a minimal inline page is served.
    static constexpr const char *PORTAL_PAGE_PATH = "/www/portal.html";

    // Runtime (loop()) WiFi loss: how often to force a fresh reconnect on top
    // of the stack's own auto-reconnect. Must comfortably exceed one full
    // connect (scan + auth + DHCP, a few seconds) or it aborts every attempt.
    static const unsigned long STA_RECONNECT_INTERVAL_MS = 15000;

    unsigned long lastRefreshTime = 0;
    unsigned long lastReconnectAttempt = 0;
    String hostName;
    // WiFi modem-sleep policy (config hw.wifiPowerSave). false = radio always
    // on (lowest Art-Net latency/jitter, best multi-device sync); applied on
    // every (re)connect via applyPowerSave().
    bool wifiPowerSave = false;
    // Tracks WiFi connection state across loop() ticks so the
    // lost/reconnected transitions are logged once, not every
    // second (B12).
    bool wifiConnected = true;

    // Set by the portal's POST handler once the user submits credentials;
    // connect() blocks on this while servicing DNS requests.
    // std::atomic (not volatile): the portal's POST handler runs on the
    // async_tcp task on ESP32 and writes newSsid/newPass before this flag;
    // the seq_cst store/load pair is what makes those writes visible to the
    // main task's poll loop in connect().
    std::atomic<bool> credentialsReceived{false};
    String newSsid;
    String newPass;
    // Set by the portal's GET /scan handler (Rescan button); connect()'s
    // portal loop runs the blocking scan on the main task and clears it.
    std::atomic<bool> scanRequested{false};

    // Applies the configured DHCP hostname; call between WiFi.mode(WIFI_STA)
    // and WiFi.begin() (see the definition for the ESP32 ordering caveat).
    void applyHostname();
    // Applies the WiFi modem-sleep policy (wifiPowerSave) to the radio.
    void applyPowerSave();
    // Called (with a 10ms delay) from every connect() wait loop, so the caller
    // can keep polling the button - see connect().
    std::function<void()> idle;
    void pollIdle();
    // Logs the IP and flips state/LED to "connected".
    void markConnected();
    // Tries WiFi.begin() with whatever credentials are already stored in
    // the WiFi stack's NVS, waiting up to timeoutMs.
    bool tryStationConnect(unsigned long timeoutMs);
    // Brings up an open AP + DNS wildcard redirect + a minimal setup page
    // on `server`, and registers the handlers that set credentialsReceived.
    void startPortal();
    // Runs the blocking WiFi scan and stores the escaped <option> list in
    // networkOptions. Call from the main task only, never from an
    // AsyncWebServer handler: on ESP8266 those run in the sys/LwIP context,
    // where a blocking scan trips the soft watchdog and reboots the board.
    void scanNetworks();
    String portalPage();
    // <option> list for the portal page, written by scanNetworks().
    String networkOptions;
#ifdef ESP32
    // Guards networkOptions: written on the main task, read by portalPage()
    // on the async_tcp task.
    std::mutex optionsMutex;
#endif

public:
    // server/dns/status outlive this Connect (owned by App) - Connect only
    // observes/uses them.
    void init(AsyncWebServer *server, DNSServer *dns, StatusLed *status);
    // Blocks until WiFi is up. A saved network is tried first; if it isn't
    // reachable, ESP8266 keeps retrying it forever, while ESP32 opens the
    // setup portal and keeps retrying in the background. With no saved
    // network (or after reset()), both open the portal. The portal path ends
    // in ESP.restart(). `idle` runs every ~10ms while blocked (App passes the
    // button poll, so a long press -> reset() still works).
    void connect(String hostName, bool wifiPowerSave, std::function<void()> idle = nullptr);
    void loop();
    void reset();
};

#endif

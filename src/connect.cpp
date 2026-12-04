#include "connect.h"

#include "Version.h"

namespace
{
const byte DNS_PORT = 53;
}

// cppcheck-suppress shadowMember  // idiomatic init(): params mirror the members they assign via this->, disambiguated explicitly below
void Connect::init(AsyncWebServer *server, DNSServer *dns, StatusLed *status)
{
    this->server = server;
    this->dns = dns;
    this->status = status;
}

void Connect::applyHostname()
{
    // Set the DHCP hostname (option 12) - must be done AFTER WiFi.mode(WIFI_STA)
    // and BEFORE WiFi.begin(). On ESP32, setting it any earlier (e.g. before the
    // STA netif exists) is silently dropped, so the lease registers a default
    // name and the router can't answer reverse-DNS lookups - which is why LAN
    // scanners like Angry IP Scanner show no host name. hostname() is the
    // portable spelling (ESP8266 LwipIntf + ESP32 WiFiGenericClass->setHostname).
    if (hostName.length())
    {
        WiFi.hostname(hostName);
    }
}

void Connect::applyPowerSave()
{
    // Default (wifiPowerSave == false) disables modem sleep so the radio stays
    // awake between AP beacons - this cuts Art-Net receive latency/jitter from
    // up to a DTIM interval (~100ms+) down to a few ms, which is the dominant
    // factor in keeping multiple WiFi nodes in sync. Costs ~20-40mA extra.
#ifdef ESP32
    WiFi.setSleep(wifiPowerSave); // false => WIFI_PS_NONE (radio always on)
#else
    WiFi.setSleepMode(wifiPowerSave ? WIFI_MODEM_SLEEP : WIFI_NONE_SLEEP);
#endif
    LOG(wifiPowerSave ? F("WiFi power save ON (modem sleep)")
                      : F("WiFi power save OFF (radio always on, low latency)"));
}

bool Connect::tryStationConnect(unsigned long timeoutMs)
{
    WiFi.mode(WIFI_STA);
    applyHostname();
    // No-arg begin() retries whatever credentials are already saved in the
    // WiFi stack's own NVS/flash - the same store a previous portal submission
    // (or ESPAsyncWiFiManager, before this) wrote (ESP32: begin(ssid, pass)
    // persists; ESP8266: connect() saves explicitly once the new network
    // connects).
    WiFi.setAutoReconnect(true);
    WiFi.begin();
    applyPowerSave();

    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs)
    {
        pollIdle();
    }
    return WiFi.status() == WL_CONNECTED;
}

void Connect::pollIdle()
{
    // Keeps the caller's housekeeping (App: the button, so a long press can
    // still reset WiFi) running while connect() blocks.
    if (idle)
    {
        idle();
    }
    delay(10);
}

void Connect::markConnected()
{
    LOG("Connected :)");
    LOG(WiFi.localIP());
    wifiConnected = true;
    status->set(StatusLed::Connected);
}

void Connect::scanNetworks()
{
    String options;
    int found = WiFi.scanNetworks();
    for (int i = 0; i < found; i++)
    {
        String ssid = WiFi.SSID(i);
        // Minimal escaping so an SSID with quotes/angle-brackets/ampersands
        // can't break out of the <option> it's dropped into.
        ssid.replace("&", "&amp;");
        ssid.replace("\"", "&quot;");
        ssid.replace("<", "&lt;");
        options += "<option value=\"" + ssid + "\">" + ssid + "</option>";
    }
    WiFi.scanDelete();
    LOG("Scan found " + String(found) + " networks");
#ifdef ESP32
    // portalPage() reads networkOptions on the async_tcp task.
    std::lock_guard<std::mutex> lock(optionsMutex);
#endif
    networkOptions = std::move(options);
}

String Connect::portalPage()
{
    // Runs inside an AsyncWebServer handler: no blocking calls here. The
    // network list comes from scanNetworks(), run by connect()'s main-task
    // portal loop (once before the AP starts, then on each /scan request).
    // Serve the styled page from LittleFS (data/www/portal.html), filling in
    // the device name, version, AP IP, and scanned networks.
    File f = ESP_FS.open(PORTAL_PAGE_PATH, "r");
    if (!f)
    {
        // Fallback: firmware flashed without `pio run -t uploadfs`, so the
        // static page isn't on the filesystem. Serve a minimal inline page
        // so WiFi setup still works.
        LOG(F("portal.html missing - serving minimal fallback page"));
        String html = F("<!DOCTYPE html><html><head><meta name=\"viewport\" "
                        "content=\"width=device-width,initial-scale=1\"><title>");
        html += hostName;
        html += F(" - WiFi Setup</title></head><body><h1>");
        html += hostName;
        html += F(" - WiFi Setup</h1><form method=\"POST\" action=\"/\">"
                  "<input name=\"ssid\" placeholder=\"Network (SSID)\" required><br><br>"
                  "<input name=\"pass\" type=\"password\" placeholder=\"Password\"><br><br>"
                  "<input type=\"submit\" value=\"Connect\"></form></body></html>");
        return html;
    }

    String html = f.readString();
    f.close();

    html.replace("{{HOST}}", hostName);
    html.replace("{{VERSION}}", VERSION);
    html.replace("{{IP}}", WiFi.softAPIP().toString());
    {
#ifdef ESP32
        std::lock_guard<std::mutex> lock(optionsMutex);
#endif
        html.replace("{{NETWORKS}}", networkOptions);
    }
    return html;
}

void Connect::startPortal()
{
    status->set(StatusLed::CaptivePortal);

    // AP_STA (not just AP) so scanNetworks() can rescan while the AP is up -
    // and, on ESP32, so the STA keeps retrying the saved network meanwhile
    // (connect() leaves the portal as soon as it gets through).
    WiFi.mode(WIFI_AP_STA);
#ifdef ESP8266
    // ESP8266 only: make sure the STA isn't hunting for a network. Its single
    // radio follows the STA across all channels while it searches, dragging
    // the AP off its channel, so phones fail to join the portal ("Connection
    // failure" on Android). connect() only opens the portal on ESP8266 when
    // there's no saved network or the user forced it with a long press, so
    // there's nothing to retry anyway. Disconnect without erasing anything.
    WiFi.setAutoReconnect(false);
    wifi_station_disconnect();
#endif
    // Initial network list. Scan before the AP comes up: the scan hops
    // channels, and here no phone is associated yet to be knocked off. After
    // this, scans run only when the user taps Rescan (GET /scan).
    scanNetworks();
    WiFi.softAP(hostName.c_str());
    IPAddress apIP = WiFi.softAPIP();

    LOG(F("Entered config mode"));
    LOG(apIP);
    LOG(hostName);

    dns->start(DNS_PORT, "*", apIP);

    server->on("/", HTTP_GET, [this](AsyncWebServerRequest *request)
               { request->send(200, "text/html", portalPage()); });

    // Rescan button. The scan itself blocks for a few seconds, which must not
    // happen here: on ESP8266 this handler runs in the sys/LwIP context and a
    // blocking scan trips the soft watchdog (reboot). So only flag the request;
    // connect()'s portal loop runs the scan on the main task, and this page
    // returns to "/" once it should be done.
    server->on("/scan", HTTP_GET, [this](AsyncWebServerRequest *request)
               {
        scanRequested = true;
        request->send(200, "text/html",
                      F("<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
                        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                        "<meta http-equiv=\"refresh\" content=\"5;url=/\">"
                        "<title>Scanning...</title><style>"
                        "body{margin:0;min-height:100vh;display:flex;align-items:center;justify-content:center;"
                        "background:#eef1f6;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,Arial,sans-serif;color:#1f2937}"
                        "div{max-width:340px;text-align:center;background:#fff;padding:32px 26px;border-radius:16px;margin:16px}"
                        "h1{margin:0 0 10px;font-size:20px;color:#1d4ed8}p{margin:0;font-size:14px;color:#6b7280;line-height:1.5}"
                        "</style></head><body><div><h1>Scanning...</h1>"
                        "<p>Looking for WiFi networks. If your phone drops off this network "
                        "during the scan, rejoin it.</p></div></body></html>")); });

    // portalPage() links /style.css (the same stylesheet the home page uses);
    // serve it straight from LittleFS. Without this route the onNotFound
    // captive-portal redirect below would bounce it back to "/" and the page
    // would render unstyled.
    server->on("/style.css", HTTP_GET, [](AsyncWebServerRequest *request)
               { request->send(ESP_FS, "/www/style.css", "text/css"); });

    server->on("/", HTTP_POST, [this](AsyncWebServerRequest *request)
               {
        if (!request->hasParam("ssid", true))
        {
            request->send(400, "text/plain", "Missing ssid");
            return;
        }
        newSsid = request->getParam("ssid", true)->value();
        // The portal page's <select> offers an "Other network..." option
        // (value "__other__") that reveals a free-text SSID field; honor it.
        if (newSsid == "__other__")
        {
            newSsid = request->hasParam("ssid_manual", true) ? request->getParam("ssid_manual", true)->value() : "";
        }
        newPass = request->hasParam("pass", true) ? request->getParam("pass", true)->value() : "";
        request->send(200, "text/html",
                      F("<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
                        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                        "<title>Connecting...</title><style>"
                        "body{margin:0;min-height:100vh;display:flex;align-items:center;justify-content:center;"
                        "background:#eef1f6;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,Arial,sans-serif;color:#1f2937}"
                        "div{max-width:340px;text-align:center;background:#fff;padding:32px 26px;border-radius:16px;margin:16px}"
                        "h1{margin:0 0 10px;font-size:20px;color:#1d4ed8}p{margin:0;font-size:14px;color:#6b7280;line-height:1.5}"
                        "</style></head><body><div><h1>Connecting...</h1>"
                        "<p>The device is rebooting and joining your network. If it doesn't come back, "
                        "rejoin this device's WiFi to retry the setup page.</p></div></body></html>"));
        credentialsReceived = true; });

    // Captive-portal detection: send every other request to the setup page.
    server->onNotFound([apIP](AsyncWebServerRequest *request)
                       {
        AsyncWebServerResponse *response = request->beginResponse(302, "text/plain", "");
        response->addHeader("Location", "http://" + apIP.toString() + "/");
        request->send(response); });

    server->begin();
}

// cppcheck-suppress shadowMember  // idiomatic connect(): params mirror the members they assign via this->, disambiguated explicitly below
void Connect::connect(String hostName, bool wifiPowerSave, std::function<void()> idle)
{
    status->set(StatusLed::Connecting);
    this->hostName = hostName;
    this->wifiPowerSave = wifiPowerSave;
    this->idle = std::move(idle);

    bool forcePortal = ESP_FS.exists(FORCE_PORTAL_PATH);
    if (forcePortal)
    {
        ESP_FS.remove(FORCE_PORTAL_PATH);
        LOG(F("WiFi reset requested - starting setup portal"));
    }
    else if (tryStationConnect(STA_CONNECT_TIMEOUT_MS))
    {
        markConnected();
        return;
    }
#ifdef ESP8266
    else if (WiFi.SSID().length())
    {
        // ESP8266 with a saved network: never fall back to the portal - keep
        // retrying until the network is back (e.g. a router still booting
        // after a power cut). The portal only opens with no saved network, or
        // after a long press (App's handler -> reset(), polled via pollIdle()).
        LOG("Saved WiFi '" + WiFi.SSID() + "' not reachable - retrying until it is (long-press the button to reset WiFi)");
        unsigned long lastRetry = millis();
        while (!WiFi.isConnected())
        {
            pollIdle();
            // The SDK retries on its own; nudge it occasionally in case it
            // gave up (e.g. after a wrong-password failure).
            if (millis() - lastRetry > STA_RETRY_INTERVAL_MS)
            {
                lastRetry = millis();
                WiFi.begin();
            }
        }
        markConnected();
        return;
    }
#endif
    else
    {
        LOG(F("No saved WiFi connection - starting setup portal"));
    }

    startPortal();

    while (!credentialsReceived)
    {
        dns->processNextRequest();
        // Rescan requested via GET /scan: run the blocking scan here, on the
        // main task, where it can't trip the ESP8266 soft watchdog.
        // (load + store, not exchange(): the ESP8266 toolchain has no
        // __atomic_exchange_1; a tap landing in between just rescans again.)
        if (scanRequested)
        {
            scanRequested = false;
            scanNetworks();
        }
#ifdef ESP32
        // ESP32 keeps retrying the saved network while the portal is up. Once
        // it gets through, reboot: the next boot connects normally (simpler
        // and safer than tearing the portal's AP/DNS/routes down in place).
        if (WiFi.status() == WL_CONNECTED)
        {
            LOG(F("Saved WiFi is back - leaving setup portal (rebooting)"));
            dns->stop();
            server->end();
            ESP.restart();
        }
#endif
        pollIdle();
    }

    dns->stop();
    server->end();
    WiFi.softAPdisconnect(true);

    LOG("Trying new network: " + newSsid);
    WiFi.mode(WIFI_STA);
    applyHostname();
    WiFi.begin(newSsid.c_str(), newPass.c_str());

    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < PORTAL_CONNECT_TIMEOUT_MS)
    {
        delay(250);
    }
    if (WiFi.status() == WL_CONNECTED)
    {
        LOG("Connected :)");
        LOG(WiFi.localIP());
#ifdef ESP8266
        // ESP8266 core 3.x defaults WiFi.persistent() to false, so begin()
        // above connected without writing the credentials to flash. Save them
        // now - only once they're proven to work: a mistyped password must not
        // be saved, or the next boot would retry it forever instead of
        // reopening the portal. (ESP32's begin() already persisted them.)
        station_config conf{};
        wifi_station_get_config(&conf);
        wifi_station_set_config(&conf);
#endif
    }
    else
    {
        LOG(F("Failed to connect to the new network - rebooting to retry"));
    }

    // Either way: reboot. On success, setup() continues normally next boot;
    // on failure, tryStationConnect() times out again and the portal
    // reopens - matches the previous wifiManager->autoConnect() behavior.
    ESP.restart();
    delay(1000);
}

void Connect::reset()
{
    LOG(F("Resetting WiFi settings :)"));

    // Belt and suspenders for B29: a LittleFS write+close is synchronous
    // (unlike WiFi.disconnect(true, true)'s NVS erase, which may not
    // complete before ESP.restart()), so this reliably forces the setup
    // portal on the next boot regardless of whether the WiFi stack's saved
    // credentials actually got erased.
    File f = ESP_FS.open(FORCE_PORTAL_PATH, "w");
    if (f)
    {
        f.close();
    }

#ifdef ESP32
    WiFi.disconnect(true, true);
#else
    // ESP8266 core 3.x: disconnect() only erases the flash-saved credentials
    // when persistent is on (default off). Erase them, so the next boot's
    // "saved network -> retry forever" path can't skip the portal if the
    // force-portal flag is lost (e.g. power cut mid-setup).
    // disconnect(false), not (true): wifioff would also persist the radio
    // mode as OFF, and the next boot would start with WiFi off in flash.
    WiFi.persistent(true);
    WiFi.disconnect(false);
    WiFi.persistent(false);
#endif
    delay(100);
}

void Connect::loop()
{
    if (millis() - lastRefreshTime > REFRESH_INTERVAL)
    {
        lastRefreshTime = millis();
        if (!WiFi.isConnected())
        {
            if (wifiConnected)
            {
                wifiConnected = false;
                lastReconnectAttempt = millis();
                LOG(F("WiFi connection lost, reconnecting in background"));
                status->set(StatusLed::Connecting);
            }
            // Non-blocking (B12). Let the WiFi stack's own auto-reconnect do
            // the work, and only nudge it every STA_RECONNECT_INTERVAL_MS.
            // reconnect() is disconnect()+connect(): calling it every tick
            // (the old 1s REFRESH_INTERVAL) aborted each attempt before the
            // association + WPA handshake + DHCP could finish, so the node
            // never came back after an AP reboot. Never opens the portal -
            // that stays a cold-boot-only behavior.
            if (millis() - lastReconnectAttempt > STA_RECONNECT_INTERVAL_MS)
            {
                lastReconnectAttempt = millis();
                LOG(F("WiFi still down - retrying"));
                WiFi.reconnect();
            }
        }
        else if (!wifiConnected)
        {
            wifiConnected = true;
            LOG(F("WiFi reconnected"));
            LOG(WiFi.localIP());
            // Re-assert the modem-sleep policy: a reconnect can reset it back
            // to the stack default.
            applyPowerSave();
            status->set(StatusLed::Connected);
        }
    }
}

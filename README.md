# ESP8266/ESP32 ArtNet Node

This firmware turns an inexpensive ESP8266/ESP32 board into an Art-Net node: it receives DMX-over-WiFi from a lighting console and drives relays, PWM dimmers, servos, or a real DMX512 line. It grew out of the need to run a simple lighting setup for community theater, shaped by three concerns:

- **Low price.** Every purchase matters for a volunteer organization with no sponsorship. Even cheap Chinese fixtures are mostly out of budget, since you can't build a usable setup from just a couple of them.
- **No lighting console.** Same budget logic: the control software has to be free, so we use [QLC+](https://www.qlcplus.org/).
- **Wireless.** Essential when you don't have a stage of your own.

The initial inspiration came [from this project](https://www.instructables.com/ESP8266-Artnet-to-DMX/).

### [ArtNet to DMX Gateway](/docs/XiaoEsp32S3_Repeater.md)

<details>
<summary>How the project evolved</summary>

The first and simplest setup used remote relays — Sonoff Basic switches and smart plugs — driven by Art-Net over WiFi. The next step was building our own dimmable LED lights, but that turned out to be less economical than buying Chinese fixtures off Amazon. Those (like the professional ones) speak DMX512, so the third step was an ArtNet-to-DMX bridge. After that, the platform grew to handle experimental devices like NeoPixel strips and servos — opening up a whole new world of possibilities for a DIY stage designer.
The last step was built-in configuration UI and [ArtNetEsp Toolbox](https://github.com/byteor/ArtNetEsp-Toolbox) mobile app.

</details>

## ArtNetESP Toolbox

A companion cross-platform mobile application - [ArtNetEsp Toolbox](https://github.com/byteor/ArtNetEsp-Toolbox) is available to control your fleet of ArtNetEsp nodes and also has some useful ArtNet tools so, check it out!

## Table of Contents

- [Getting Started](#getting-started)
- [Device Types](#device-types)
    - [DIMMER](#dimmer)
    - [RELAY](#relay)
    - [SERVO](#servo)
    - [REPEATER](#repeater)
    - [STRIP](#strip)
    - [DMX_EFFECT](#dmx_effect)
- [Controls](#controls)
    - [Indicator LED](#indicator-led)
    - [Button](#button)
    - [OLED Screen](#oled-screen)
- [WiFi connection and Captive Portal](#wifi-connection-and-captive-portal)
- [Web UI](#web-ui)
    - [Architecture](#architecture)
    - [Building and uploading](#building-and-uploading)
- [Default DMX preset](#default-dmx-preset)
- [REST API](#rest-api)
    - [GET /config](#get-config)
    - [GET /status](#get-status)
    - [POST /config](#post-config)
    - [POST /reboot](#post-reboot)
    - [POST /reset-wifi](#post-reset-wifi)
    - [GET /heap](#get-heap)
    - [GET /preset, POST /preset](#get-preset-post-preset)
    - [GET /dmx-input](#get-dmx-input)
- [OTA](#ota)
- [Upgrading](#upgrading)
- [TODO List](#todo)
- [Versioning](#versioning)
- [Version History](#version-history)
- [Supported Boards](#boards)
    - [ESP8266](#esp8266)
    - [ESP32](#esp32)

## Getting Started

### What you'll need

- An ESP8266 or ESP32 board from the [supported list](#implementations) (a `seeed_xiao_esp32s3` is a good pick for a DMX gateway).
- A USB cable and [PlatformIO](https://platformio.org/) (the `pio` CLI, or the VS Code extension). VS Code extension is much easier for starts.
  No need to install Arduino IDE or board definitions - PlatformIO handles all that automatically.
- `git` and `python` - the build auto-increments the version via a git submodule.
- For a DMX512 gateway only: an RS485 transceiver wired to the board's DMX pins (see the [REPEATER](#repeater) section).

### 1. Get the code

```bash
git clone https://github.com/byteor/ArtNetEsp.git
cd ArtNetEsp
git submodule update --init --recursive   # required - pulls in the version-increment script
```

### 2. Flash the firmware and filesystem

Pick the `<env>` that matches your board from the [implementations list](#implementations) (e.g. `seeed_xiao_esp32s3`, `d1_mini`, `esp32-devkitc-v4`), connect the board over USB, then:

```bash
pio run -e <env> -t upload     # flash the firmware
pio run -e <env> -t uploadfs   # flash the filesystem (web UI + default config) to LittleFS
```

Both steps are needed on a fresh board: `upload` writes the firmware, `uploadfs` writes the [Web UI](#web-ui) and default config. To watch the boot log, add `-t monitor` (115200 baud).

### 3. Connect it to WiFi

On first boot the device has no network, so it opens a [Captive Portal](#wifi-connection-and-captive-portal):

1. Connect your phone or laptop to the `ArtNet-...` WiFi network it broadcasts.
2. The portal opens automatically (or browse to [192.168.4.1](http://192.168.4.1)); pick your network and enter the password.
3. The device reboots and joins your WiFi.

### 4. Configure and use it

Once it's on your network, open its [Web UI](#web-ui) at `http://<hostname>.local/` to set the hostname, Art-Net universe, and [DMX devices](#device-types). Point your lighting console ([QLC+](https://www.qlcplus.org/)) at the device's universe and you're live.

To update later without USB, use [OTA](#ota).

## Device Types

One controller can utilize several DMX devices of different types (it has to work but wasn't properly tested other than 3 DIMMER channels on ESP8266).

- ESP8266 is limited to 4 DMX devices
- ESP32 is limited to 8

Such limits are not a memory or performance concern, or a result of testing, but rather random numbers.

### DIMMER

Uses **two** DMX channels starting at `channel`: `channel` translates the DMX value to PWM on the selected `pin`, and `channel + 1` controls strobe speed (0 = steady on, higher values = faster strobing - `pulse`/`multiplier` tune the strobe timing).

There is a global setting for PWM frequency - `freq`. See [GET config](#get-config)

`level` - TBD

```json
	"dmx": [
		{
			"channel": 10,
			"type": "DIMMER",
			"pin": 5,
			"level": "HIGH"
		}
	]
```

### RELAY

Uses one DMX `channel`. When a value reaches `threshold` the output `pin` changes its `level` to 'active' which could be either `HIGH` or `LOW`.

The JSON `type` for this device is `"BINARY"`, kept for compatibility with existing configs. `"RELAY"` is also accepted as an alias when POSTing `/config`, but `GET /config` will continue to return `"BINARY"`.

```json
	"dmx": [
		{
			"channel": 10,
			"type": "BINARY",
			"pin": 5,
			"level": "HIGH",
      "threshold": 127
		}
	]
```

### SERVO

TBD

### REPEATER

Repeater is used to connect a physical DMX512 interface.
RS485 adapter is required. ESP32 chips seem to have lower latency.

The whole ArtNet dataframe of 512 bytes will be sent to DMX512.

_Universe is ignored for now_

- ESP8266 uses UART1, `Serial1`
- ESP32 can use any GPIO pins that can be defined in the board config section in `platformio.ini`, otherwise default values will be used.

```json
	"dmx": [
		{
			"type": "REPEATER"
		}
	]
```

### STRIP

Drives an addressable LED strip (WS2812 / WS2812B / SK6812-RGB class) with built-in effects: Fire, Spark and Wonder. The strip uses one DMX channel; the value on that channel selects the effect (`0` = off). Each effect has its own settings in the web UI.

Config keys: `length` (LEDs, 1-300, default 60), `colorOrder` (default `GRB`), `pin`, `effects` (per-effect overrides). Max strips: ESP8266 1, ESP32 8, ESP32-S2/S3 4.

See **[docs/STRIP_EFFECTS.md](docs/STRIP_EFFECTS.md)** for the DMX value table, every effect's settings, wiring and pin rules, and the migration note for older Wonder cues.

```json
	"dmx": [
		{
			"channel": 10,
			"type": "STRIP",
			"pin": 3,
			"length": 60,
			"colorOrder": "GRB"
		}
	]
```

### DMX_EFFECT

Runs a built-in effect on the node's physical DMX512 output (the same DMX port and buffer the [REPEATER](#repeater) uses), so you can drive DMX fixtures without the console sending every channel. One DMX input channel selects the effect (`0` = off); each effect's settings, including which output channels it drives, live in the web UI. The first effect is **Blink** (value `1`), mainly for testing: it toggles one output channel (default `14`).

You can have several DMX_EFFECT devices on one board, all sharing the DMX output. A DMX_EFFECT can't be used with a REPEATER on the same board: the REPEATER wins, and the DMX_EFFECT devices are disabled.

See **[docs/DMX_EFFECTS.md](docs/DMX_EFFECTS.md)** for the DMX value table, every effect's settings and the rules.

```json
	"dmx": [
		{
			"channel": 1,
			"type": "DMX_EFFECT",
			"effects": { "blink": { "channel": 14, "periodMs": 1000 } }
		}
	]
```

## Default DMX preset

A **default preset** is a set of DMX values the node uses whenever no Art-Net is coming in: WiFi is down or off, or no console is on the network. The devices get those values **as if a console had sent them**, so a relay can switch on, a dimmer can sit at half, a DMX_EFFECT can start an effect, or a REPEATER can put a fixed look on the DMX line.

- It's active from power-on until the first Art-Net packet arrives (including while WiFi is still connecting), and again after **5 s** without Art-Net. The console takes over again with its next packet.
- Channels not in the preset are 0.
- Before any console has been heard, every device gets the preset. After that, it replaces the blackout of devices with **blackout** enabled; devices with blackout turned off keep holding their last value.
- With no preset saved, nothing changes: devices black out on DMX silence as before.

Edit it on the web UI's **Preset** tab (which can also capture the console's current output), or with `POST /preset`. The format is a JSON object mapping DMX channel to value:

```json
{ "1": 33, "2": 11 }
```

It's saved on the device (`/config/preset.json`) and takes effect immediately, without a reboot. Note: `pio run -t uploadfs` replaces the whole filesystem, so it erases the preset along with the config.

## Controls

### Indicator LED

#### Blinking patterns

- **Solid dimmed** - normal operating mode
- **Fast blinking** - trying to connect to WiFi
- **Slow blinking** - soft AP mode
- **Very fast blinking + repeated "FATAL" message on serial** - filesystem failed to mount; device halted in safe mode, serving a diagnostic page (chip ID, failure reason, re-flash instructions) from an open WiFi AP named `ArtNet-<chip id>-SAFE` at [192.168.4.1](http://192.168.4.1). Re-flash the firmware and filesystem image (`pio run -t upload` and `pio run -t uploadfs`)

### Button

#### Short press

Short press toggles the output for Relay/Binary DMX devices

#### Long press

Long press (longer than 5 seconds) will reset WiFi settings

### OLED Screen

TBD

## WiFi connection and Captive Portal

On startup the device tries its saved WiFi network for 10 seconds. What happens if that fails depends on the chip:

- **No saved network** (first boot, or after a WiFi reset): the Captive Portal starts on both chips, reachable at [192.168.4.1](http://192.168.4.1).
- **ESP8266 with a saved network:** the device **never** falls back to the Captive Portal - it keeps retrying the saved network until it comes back (e.g. a router still booting after a power cut), however long that takes. To get to the portal, reset WiFi: long-press the button (5 s by default), or `POST /reset-wifi` while the device is still online.
- **ESP32 with a saved network:** the Captive Portal starts, and the device keeps retrying the saved network in the background at the same time. If the saved network comes back first, the device leaves the portal and reboots onto it.

A WiFi reset (long press or `POST /reset-wifi`) erases the saved network and reboots into the Captive Portal. Credentials entered in the portal are only saved once the device has actually connected with them - a mistyped password reboots back into the portal instead of being remembered.

The portal's network list is scanned once when the portal starts; tap the Rescan (↻) button to refresh it (phones may briefly drop off the setup network during a rescan, as the single radio leaves its channel to scan).

WiFi connection is constantly being checked every second. If connection is lost _after_ startup, the device keeps running - DMX devices, Art-Net, the web UI/API, etc. are unaffected - and the WiFi stack's auto-reconnect retries the last-known network in the background, with a forced fresh reconnect at most every 15 seconds (so each attempt has time to finish association, WPA handshake and DHCP - e.g. after the access point reboots). The Captive Portal is **not** re-opened for a runtime disconnect; only a fresh boot falls back to it, as described above.

## Web UI

Once the device is on your network, its home page (`http://<device-ip>/` or `http://<hostname>.local/`) is a configuration app - a [Preact](https://preactjs.com/) single-page application that drives the [REST API](#rest-api). It lets you:

- see the current firmware version and device info;
- set the hostname and Art-Net universe;
- add / edit / remove DMX devices;
- change advanced hardware settings and enable HTTP auth (tucked behind an **Advanced** section, since a wrong pin can lock you out);
- **Reboot** the device or **Reset WiFi**, each with a confirmation.

Changes are saved one section at a time; when a change needs a restart, a "reboot required" banner appears. The app shares the same look as the [Captive Portal](#wifi-connection-and-captive-portal).

> **Canonical UX contract:** the SPA's information architecture, per-section fields, and behavior are specified (and versioned) in [`docs/API_UX_DESIGN.md`](docs/API_UX_DESIGN.md) — follow it when reconstructing the UI so the UX stays identical.

### Architecture

- **Source** lives in [`web/`](web/) - a Vite + Preact + TypeScript project: components under `web/src/`, and the shared stylesheet (`style.css`) plus the captive-portal page (`portal.html`) under `web/public/`.
- **`npm run build`** minifies everything into `data/www/` (`index.html`, `app.js`, `portal.html`, `style.css`). That output is **committed** to the repo, so building/flashing the firmware never requires Node - only changing the UI does.
- On the device the app is served straight from the LittleFS filesystem (`/www/`) by the same async web server that serves the REST API, so every call is same-origin (no CORS).
- There is no separate minification step in the firmware build any more - Node/Vite does it all.

### Building and uploading

You only need Node/npm when you change the UI.

```bash
cd web
npm install                              # once

# Live development against a real device (hot reload; REST + assets proxied):
DEVICE=http://<hostname>.local npm run dev

# Produce the minified bundle into ../data/www (commit the result):
npm run build
```

Then flash the filesystem image to the device from the repo root:

```bash
pio run -e <env> -t uploadfs             # writes data/ (web UI + default config) to LittleFS
```

`uploadfs` (and `buildfs`) automatically run `npm run build` for you first when Node/npm are installed (a `tools/build_web.py` PlatformIO hook; the first run also does `npm install`), so the flashed image is always fresh. Without the toolchain it prints a warning and flashes the committed `data/www/` as-is.

> Even with the auto-rebuild hook, re-run `npm run build` and **commit** `data/www/` after editing anything under `web/` - that committed output is what CI and Node-free machines (and OTA `littlefs.bin` uploads) actually serve.

## Variations

### Sonoff Basic

- [x] OTA is disabled
- [x] Only RELAY device type is supported

## REST API

> **Canonical contract:** [`docs/API_UX_DESIGN.md`](docs/API_UX_DESIGN.md) is the authoritative, versioned spec of the REST API for client authors (and is authoritative on any conflict with the prose below). The reference here is a human-friendly walkthrough.

### GET /config

Response example:

```json
{
    "configVersion": 1, // Schema version of the persisted config (informational; no migrations yet)
    "_needReboot": false, //reboot needed flag indicating config changes were not applied yet
    "hw": {
        "freq": 600, // PWM frequency
        "ledPin": 2, // GPIO pin cooected to indicator LED
        "buttonPin": 0, // GPIO pin connected to button
        "longPressDelay": 5000, // Duration in ms to cause a 'factory reset'
        "wifiPowerSave": false, // false (default) keeps the WiFi radio always on for lowest Art-Net latency / tightest multi-device sync; true re-enables modem sleep to save power
        "authEnabled": false, // If true, require HTTP basic-auth for POST /config, /reboot, /reset-wifi and /update
        "authUser": "", // Basic-auth username (used only if authEnabled)
        "authPass": "" // Basic-auth password (used only if authEnabled)
    },
    "info": {
        // Runtime WiFi/build/chip identity - same fields as GET /status, nested here for back-compat
        "id": "d6b6b8",
        "chip": "ESP32",
        "version": "2021.4",
        "built": "2026-06-13 14:05:21.993261",
        "max_dmx_devices": 8,
        "ssid": "BAM",
        "rssi": -47,
        "uptime": 123456,
        "free_heap": 47820,
        "ota": true // Whether the OTA /update endpoint is compiled in (false on sonoff builds)
    },
    "id": "d6b6b8", // Chip ID
    "host": "GREEN-d6d8", // Host name (used in ArtNet discovery)
    "dmx": [
        // An array of virtual DMX devices (up to 4 on ESP8266 / 8 on ESP32)
        {
            "channel": 8, // DMX channel
            "type": "DIMMER", // Device type - DIMMER | RELAY | SERVO | REPEATER | STRIP | DMX_EFFECT
            "pin": 5, // Output pin
            "level": "HIGH", // Output pin 'active' level - LOW | HIGH
            "threshold": 127, // A level at such RELAY changes its state
            "blackout": true // If true (default), set this device to 0 after 5s without an ArtNet frame
        }
    ]
}
```

### GET /status

A lightweight poll endpoint - the runtime `info` fields (no `dmx[]` array) plus the `_needReboot` flag, useful for a UI that polls periodically without re-fetching the whole config. `_needReboot` clears to `false` after a reboot, so a polling client can drop its "reboot required" prompt automatically.

Response example:

```json
{
    "id": "d6b6b8",
    "chip": "ESP32",
    "version": "2026.1.35",
    "built": "2026-06-13 14:05:21.993261",
    "max_dmx_devices": 8,
    "ssid": "BAM",
    "rssi": -47,
    "uptime": 123456,
    "free_heap": 47820,
    "artnet_packets": 18234,
    "artnet_frames": 18190,
    "artnet_dispatched": 17012,
    "artnet_coalesced": 1178,
    "artnet_max_drain": 6,
    "ota": true,
    "_needReboot": false
}
```

Art-Net receive diagnostics (counters since boot):

| Field | Meaning |
|---|---|
| `artnet_packets` | UDP datagrams read from the Art-Net socket (any opcode or universe, incl. ArtPoll) |
| `artnet_frames` | ArtDmx frames received for the configured universe |
| `artnet_dispatched` | Frames applied to the devices - at most one per main-loop pass, always the newest |
| `artnet_coalesced` | Frames skipped because a newer one arrived in the same pass (stale frames dropped instead of queued) |
| `artnet_max_drain` | Most datagrams read in one loop pass (capped at 32); values near the cap mean the receive queue backed up |

### POST /config

Payload example (see response example for details):

```json
{
    "hw": {
        "freq": 600,
        "ledPin": 2,
        "buttonPin": 0,
        "longPressDelay": 5000
    },
    "host": "BLACK",
    "dmx": [
        {
            "channel": 9,
            "type": "DIMMER",
            "pin": 14,
            "level": "LOW"
        }
    ]
}
```

it is not required to send the whole payload, it can be partial, missing elements are ignored:

```json
{
    "dmx": [
        {
            "channel": 9
        }
    ]
}
```

The request is queued and applied on the device's next main-loop iteration (effectively immediate), not while the response is being sent. Response:

```json
{ "status": "pending" }
```

with HTTP `202 Accepted`. Use `GET /config` afterward to confirm the new values and check `_needReboot`.

### Important notes:

- After changes have been made, a reboot required to apply them
- `dmx` is an array since one device may implement multiple functions. Elements are not named but index beased, therefore **all** `dmx` elements have to be present with any update to `dmx` collection!

### HTTP basic-auth

Set `hw.authEnabled: true` (with `hw.authUser`/`hw.authPass`) via `POST /config` (then `POST /reboot`) to require HTTP basic-auth for `POST /config`, `POST /reboot`, `POST /reset-wifi`, `POST /preset` and OTA `/update`. `GET /config`, `GET /status`, `GET /heap`, `GET /preset`, `GET /dmx-input` and the static web UI (`/`) remain unauthenticated. Off by default - existing configs are unaffected.

### POST /reboot

Makes a device to reboot. No payload required

### POST /reset-wifi

Resets WiFi settings and reboots

### GET /heap

Returns the heap size

### GET /preset, POST /preset

`GET /preset` returns the [default DMX preset](#default-dmx-preset) as `{"<channel>": <value>, ...}` (`{}` when there is none). `POST /preset` replaces the whole preset with the posted object (`{}` clears it). Channels must be `"1"`-`"512"` and values integers `0`-`255`; an invalid entry rejects the whole request with `400 {"error": "..."}`. A valid request returns `202 {"status":"pending"}` and is applied within a moment, without a reboot. `GET /status` reports `preset_channels` (how many channels are saved) and `preset_active` (whether the preset is driving the devices right now).

```bash
curl -X POST -H 'Content-Type: application/json' -d '{"1": 33, "2": 11}' http://<device>/preset
```

### GET /dmx-input

The last Art-Net frame received on the node's universe: `{"received": true, "age_ms": 120, "values": {"1": 33, "2": 11}}`, listing non-zero channels only. `received` is `false` until the first frame since boot. The web UI uses it to capture the console's current output as the preset.

## OTA

OTA is supported via the [http://<DEVICE_IP>/update](http://<DEVICE_IP>/update) URL, also reachable from the **Open firmware updater** link in the web UI's **System** tab. That link is shown only when OTA is compiled in (it's stripped on the `sonoff_basic`/`sonoff_s31` builds via `DISABLE_OTA`); the UI hides it based on the `info.ota` flag from `GET /status`.

---

## Upgrading

### ESP32: filesystem switched from SPIFFS to LittleFS (v2026.1.28+)

ESP32 builds now use **LittleFS** instead of SPIFFS - matching ESP8266, which has always used LittleFS. SPIFFS and LittleFS use incompatible on-flash formats, so **the first update to this version on an already-deployed ESP32 device can't read its existing filesystem contents** - `/config/config.json`, `/config/default.json`, and the web UI (`/www/*`) all become unreadable, and the partition is reformatted empty on boot.

**WiFi is unaffected** - saved network credentials live in the ESP32's own NVS storage, separate from this filesystem, so the device reconnects to your network automatically. The captive portal does **not** open.

What's lost is everything that lived in `/config/config.json`: hostname, universe, PWM frequency, and any configured DMX devices (e.g. a REPEATER) all revert to firmware defaults (empty device list, default hostname).

To recover:

1. Reflash **both** the firmware and the filesystem image - `pio run -t upload` and `pio run -t uploadfs` (or the equivalent `firmware.bin`/`littlefs.bin` OTA uploads). This restores `default.json` and the web UI.
2. Re-apply your DMX/device configuration via [`POST /config`](#post-config), then [`POST /reboot`](#post-reboot).

ESP8266 devices are unaffected - they've always used LittleFS.

---

## Security model

ArtNetEsp is designed for a **trusted private LAN** (a theater's own WiFi).
Know what that implies before putting a node on a shared network:

- **Transport is plain HTTP** — these chips can't realistically serve TLS.
  Anyone who can sniff the LAN can read all traffic, including HTTP basic-auth
  credentials.
- **Art-Net is unauthenticated UDP by protocol** — anyone on the LAN can send
  DMX frames to the node. That's how Art-Net works everywhere.
- **HTTP basic-auth is optional and off by default** (`hw.authEnabled`). With
  it off, anyone on the LAN can reconfigure the node (`POST /config`) or flash
  new firmware (`/update`). Enable it if the WiFi is shared beyond the crew.
- **The auth password is write-only over the API** — `GET /config` returns it
  redacted (`""`), and an empty password in `POST /config` means "unchanged".
- **Host-header validation** rejects requests that address the device by an
  unrecognized name (a DNS-rebinding/CSRF guard). Use the device IP,
  `<host>`, or `<host>.local` (any `<host>.<suffix>` works).
- **WiFi setup happens over an open AP** with a plain-HTTP form — do it when
  no untrusted party is in radio range.
- **Storage is unencrypted flash**: WiFi credentials live in the WiFi stack's
  NVS, and the config (including the auth password) in `/config/config.json`.
  Physical access to the board means full access.

---

## TODO:

- [x] Root HTML - reset button
- [x] Root HTML - templates showing the host name and version
- [x] Root HTML - CSS
- [ ] BUG: Reboot doesn't always work correctly on Sonoff Basic
- [ ] Document all known implementations
- [x] DMX: support multiple universes (one per physical device)
- [ ] DMX: single-channel Dimmer (new type)
- [x] DMX: NeoPixel strip (new type)
- [x] Strobe: Flip
- [x] Strobe: Fix Stroboscope (or remove stroboscope at all)
- [x] ArtNet: BUG: Repeater skips broadcasts
- [x] ArtNet: Discovery
- [x] BUG: only one DMX config works
- [x] Support ESP32
- [x] Repeater mode for ESP32
- [ ] Respect Universe in Repeater mode
- [x] Reconnect on WiFi disconnects
- [x] Make blackout on DMX timeout optional
- [x] Rename Strobe class (it is meaningless)

## Versioning

Since **2025.1** [Platformio version increment script](https://github.com/sblantipodi/platformio_version_increment) is used to auto increment build versions.
It requires `python` to be installed.
Run the following before the first build to download the script:

```bash
git submodule update --init --recursive
```

The configuration web app has its own Node toolchain and is built separately - see [Web UI → Building and uploading](#building-and-uploading). Its built output is committed under `data/www/`, so a normal firmware build/flash does not need Node.

## Version History

### 2026.2

A large internal refactor (the `big-refactor` branch) plus a new configuration web app. Externally-visible behavior (REST schema, filesystem paths, board pins) is unchanged except where noted.

- **Configuration [Web UI](#web-ui)** - the home page is now a Preact single-page app: shows the firmware version and configures everything (hostname, universe, DMX devices, advanced hardware/auth) over REST, with Reboot and Reset-WiFi.
- **Redesigned, mobile-friendly captive portal**, served as a static asset and sharing the web app's styling.
- **In-house captive portal** (replaced the third-party WiFi manager); `POST /reset-wifi` now reliably forces the setup portal on next boot.
- **mDNS + NetBIOS** name advertising (`<hostname>.local`) and a corrected DHCP hostname.
- **ESP32 filesystem moved from SPIFFS to LittleFS** - see [Upgrading](#esp32-filesystem-switched-from-spiffs-to-littlefs-v2026128).
- **Optional HTTP basic-auth** for config / reboot / reset-wifi / OTA.
- **Per-device "blackout on DMX signal loss"** option (DMX-timeout blackout is now configurable).
- Repeater on ESP32 actually works (DMX sender on Core 1); tested on ESP32, ESP32-S3.
- **Fixed Art-Net receive lag** - the node read only one UDP packet per main-loop pass, so at 40 fps (or with uneven/bursty senders) frames queued up and the lights fell hundreds of ms behind the console. It now drains the queue every pass (up to 32 packets / 4 ms) and applies only the newest frame. New `GET /status` counters (`artnet_packets`, `artnet_frames`, `artnet_dispatched`, `artnet_coalesced`, `artnet_max_drain`) show what's happening.
- **Fixed: node never rejoined WiFi after an access-point reboot** - the runtime reconnect fired every second, aborting each attempt before it could finish. It now relies on the WiFi stack's auto-reconnect and forces a fresh reconnect at most every 15 s.
- Source restructured into `app/`/`core/`/`net/`/`platform/` layers with a host-side unit-test suite; web assets built with a Vite/Preact toolchain (see [AGENTS.md](AGENTS.md)).

### 2025.1

- Repeater on ESP32
- Automatic build timestamp and build number

### 2024.1

- Updated dependencies
- new DMX library
- ArtNet discovery
- Reconnect on WiFi disconnect
- Universe support

### 2021.4

- FIXED: multiple DMX channels actually work
- DIMMER: button enables/disables -> On/Off
- Support ESP32 (not field tested yet)

### 2021.3

- FIXED: Repeater skips broadcasts. AsyncUDP rules! But this comes with a high price of dropping ArtNet Discovery feature
- FIXED: OTA was not working because of wrong memory allocation

### 2021.2

- DMX Gateway
- OTA updates (not for boards with 1M flash)
- Relay - temporary flip - switch the On/Off state on the button press
- default HTML page - pointing to config and BitBucket
- correct PlatformIO settings for LittleFS
- OLED - support both 128x64 and 128x32 resolutions

### 2021.1

- Servo
- Dimmer
- Relay
- OLED support
- Long press to reset

---

## Boards

### ESP8266

#### Sonoff Basic

Works as a **relay** only, no OTA, no USB, you need a USB-to-Serial adapter to flash it.
`[env:seeed_xiao_esp32s3]`

#### Sonoff S31

Has a bit more memory than Basic, smart plug form factor, but harder to flash (no convenient socket, no USB)
`[env:sonoff_s31]`

#### Lolin D1 Mini

[D1 mini](https://www.wemos.cc/en/latest/d1/d1_mini.html) is a real workhorse, my favorite 8266 board. I control dimmers, servos, use it as repeaters.
`[env:d1_mini]` or `[env:d1_mini_oled]`

#### NodeMCUv2

[Node MCU](https://www.seeedstudio.com/NodeMCU-v2-Lua-based-ESP8266-development-kit.html) is the most known ESP8266 board, it is great, but D1 Mini is smaller and so more versatile.

### ESP32

#### XIAO ESP32S3

I really love this board, the only downside is its price and a limited number of GPIO.
[XIAO S3 Repeater](/docs/XiaoEsp32S3_Repeater.md)
`[env:seeed_xiao_esp32s3]` or `[env:seeed_xiao_esp32s3_oled]`

#### ESP32 Devkit

[ESP32 Devkit](https://docs.espressif.com/projects/esp-idf/en/release-v4.2/esp32/hw-reference/esp32/get-started-devkitc.html) is a big brother of NodeMCU. The same concept and form factor, nice family of boards, just keep an eye on the actual ESP32 module it equipped with, it may require to adjust PlatformIO config.
`[esp32-s3-devkitc-1`]

#### ESP32 S3 Devkitc

[DevKitC](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html) is a really cool and feature rich board. I haven't really used it for ArtNet/DMX, just tested if the project builds for this target.
`[esp32-s3-devkitc-1]`

#### Lolin S2 Mini

Wanted to use it but experienced some issues with early versions, had hard times flashing it, so focused on more friendly ESP32 boards. Keeping the build configuration for future use.
`[lolin_s2_mini]`

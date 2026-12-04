# ArtNetEsp — REST API & UI Design Contract

**Contract version: 2.4.0** · Last updated: 2026-12-04 · Applies to firmware 2026.2.x

## 1. Purpose & authority

This is the **canonical specification** of ArtNetEsp's HTTP REST API and its
configuration single-page app (SPA). Any agent (or person) building an API
client, an alternate UI, or reconstructing this UI **MUST** follow this document
so the user-facing behavior (UX) stays identical across implementations.

On conflict, **this document is authoritative for *intended* behavior**; the
source code is the implementation and may contain incidental detail. The
implementation lives in `src/net/webApi.cpp` (REST), `src/config.cpp` +
`src/core/configModel.h` + `src/core/configCodec.h` (config schema),
`src/core/dmxTypes.h` (device-type enum), and `web/src/**` (the SPA). README has
human-facing prose for the same surfaces; **this doc wins on conflict**.

Scope of this contract: the **REST API** and the **configuration SPA** served at
`/`. The captive-portal WiFi-setup page is intentionally **out of scope** here
(see `README.md` → "WiFi connection and Captive Portal").

## 2. Versioning & how to catch up

The contract carries a **semantic version** `MAJOR.MINOR.PATCH`, independent of
the firmware version and of `CONFIG_SCHEMA_VERSION` (§6):

| Bump | When |
|---|---|
| **MAJOR** | A backwards-incompatible change (removed/renamed/retyped field or endpoint, changed status code or semantics). Avoid — see §3. |
| **MINOR** | A backwards-compatible addition (new endpoint, new optional field, new UI control/section, new enum value). |
| **PATCH** | Clarification, wording, or a purely cosmetic UI change that does not alter information architecture or behavior. |

**Catching up:** the [Changelog](#10-changelog) is append-only, newest first,
and every entry is tagged `Compatible` or `Breaking`. An agent that last synced
at version *X* reads every entry **newer than *X*** to learn exactly what changed
and whether its existing client/UI still conforms. If you only know the firmware
version, map it via the changelog's "firmware" note.

This contract version is **separate** from:
- `CONFIG_SCHEMA_VERSION` (the persisted-config schema integer, §6) — bumped only
  when the on-disk/JSON config shape changes in a way needing migration.
- the firmware version (`2026.2.x`) — auto-bumped on every build/flash.

## 3. Backwards-compatibility policy (best-effort)

The REST API is kept **backwards-compatible on a best-effort basis**. Follow
these rules — each already has precedent in the codebase:

- **Additive only.** Do not remove, rename, or change the type/units/semantics of
  an existing JSON field, endpoint, or status code.
- **New fields are optional with safe defaults.** A request that omits a new key
  must behave exactly as before. Precedent: `hardwareFromJson` leaves any missing
  `hw.*` key at its existing value (`src/core/configCodec.h`); additive fields
  like `hw.authEnabled`, `hw.wifiPowerSave`, `dmx[].blackout` all default such
  that pre-existing configs are unaffected.
- **Keep accepting legacy values.** Precedent: device type accepts both `BINARY`
  and `RELAY` on input, and any unrecognized type maps to `DISABLED` rather than
  erroring (`src/core/dmxTypes.h`). Never reject input that an older client
  legitimately sent.
- **Responses only grow.** Add fields to responses; never drop or repurpose one.
  Clients must ignore unknown fields.
- **Breaking change of last resort:** if unavoidable, bump this contract's
  **MAJOR**, bump `CONFIG_SCHEMA_VERSION`, and add migration logic keyed on the
  incoming `configVersion` (the hook already exists in
  `Config::configFromJson`). Document the migration in the changelog entry.

## 4. Change process — *from now on*

Whenever you change **any** of: an endpoint (path/method/request/response/status/
semantics), the config JSON schema (a field, type, default, or enum value), the
`info`/`status` fields, the auth model, **or** the SPA's information architecture
/ per-section field set / save semantics / visibility rules / user-visible
behavior — you **MUST**, in the same change:

1. Update the relevant section(s) of this document.
2. Bump the **contract version** per §2.
3. Add a **changelog** entry (§10) tagged `Compatible` or `Breaking`.

Pure visual/CSS tweaks that don't change IA or behavior → PATCH (or no bump).
This rule is mirrored in `AGENTS.md` so contributors and agents see it at the
point of change.

## 5. REST API

### 5.1 Conventions

- **Base URL:** the device root — `http://<host>.local/` (mDNS/NetBIOS name from
  `config.host`) or `http://<device-ip>/`. HTTP, port **80**. No HTTPS.
- **Content type:** JSON request/response unless noted (`GET /heap` is plain
  text). The SPA is same-origin with the API (served from the same device).
- **Static UI:** `GET /` serves `index.html`; the bundle (`/app.js`, `/style.css`)
  and `/portal.html` are static files under the device FS (`/www/`).
- **Unknown route:** `404 text/plain "Not found"`.
- **Host header (v2.0.0):** requests must address the device as its IP, its
  configured `host`, or `host.<label>` with exactly one trailing label (e.g.
  `host.local`, `host.lan`) — a second dot (e.g. `host.attacker.com`) is
  rejected; anything else gets `403 text/plain`. This is a DNS-rebinding/CSRF
  guard. Clients that omit the Host header entirely are allowed.

### 5.2 Authentication

Optional HTTP **Basic** auth, off by default, gated by `hw.authEnabled`
(credentials `hw.authUser` / `hw.authPass`):

| Route | Auth required when `authEnabled` |
|---|---|
| `POST /config`, `POST /reboot`, `POST /reset-wifi`, `POST /preset`, `/update` (OTA) | **Yes** |
| `GET /config`, `GET /status`, `GET /heap`, `GET /preset`, `GET /dmx-input`, static UI (`/`, `/app.js`, …) | No |

When required and missing/wrong, the server replies **`401`** with a
`WWW-Authenticate` challenge. Same-origin browser `fetch` lets the browser handle
the challenge; an API client should send an `Authorization: Basic …` header.

### 5.3 Endpoints

| Method | Path | Auth | Success | Notes |
|---|---|---|---|---|
| GET | `/config` | no | `200` JSON | Full config envelope (§6) **plus** nested `info` (§6.5). |
| POST | `/config` | yes | **`202`** `{"status":"pending"}` | **Async-staged** — see §5.4. `413 {"error":"update too large"}` if body too big; `401` if auth. |
| GET | `/status` | no | `200` JSON | The `info` fields (§6.5) **plus** `_needReboot`. Lightweight poll. |
| POST | `/reboot` | yes | `200` `{"reboot":"OK"}` | Device restarts ~200 ms after replying. |
| POST | `/reset-wifi` | yes | `200` `{"reset":"OK"}` | Clears saved WiFi and reboots into the captive portal. |
| GET | `/heap` | no | `200` `text/plain` | Free-heap bytes as a decimal string. |
| GET | `/preset` | no | `200` JSON | The default DMX preset (§5.6), `{}` when none. |
| POST | `/preset` | yes | **`202`** `{"status":"pending"}` | Replaces the whole preset (`{}` clears it); validated synchronously, applied + persisted on the next main-loop iteration, **live (no reboot)**. `400 {"error":"<reason>"}` if invalid. |
| GET | `/dmx-input` | no | `200` JSON | Last Art-Net frame received on the node's universe: `{"received": bool, "age_ms": int, "values": {"<channel>": <value>}}` (non-zero channels only; `received:false` + empty `values` before the first frame). For "capture as preset". |
| any | `/update` | yes* | ElegantOTA UI/API | **Present only when `info.ota === true`** (compiled out via `DISABLE_OTA` on sonoff builds). *Auth-gated only when `authEnabled`. |

### 5.4 `POST /config` semantics (read carefully)

- **Async, staged.** The handler validates size, stages the raw body, and returns
  **`202 {"status":"pending"}`** immediately. The device applies it on its next
  main-loop iteration (`Config::applyPendingUpdate`). The response does **not**
  mean "applied" — the client must **re-`GET /config`** after a short delay
  (~500 ms) to confirm the persisted result and read the new `_needReboot`.
- **Partial / section-scoped.** The body may contain any subset of top-level keys
  (`host`, `universe`, `hw`, `dmx`). Omitted keys are untouched. `hw` is merged
  per-field. The SPA always saves **one section at a time** to keep payloads
  small.
- **`dmx[]` is whole-array, index-based.** If present and non-empty, the entire
  array **replaces** the stored one. To change one entry, send the **whole**
  array. An **empty array is ignored** (no-op) — you cannot delete the last entry
  this way; instead set a device's `type` to `DISABLED`.
- **Size limits.** The staged body must be `< CONFIG_BUFFER_SIZE` (**4096** bytes
  on ESP32, **2048** on ESP8266) or the server replies
  `413 {"error":"update too large"}`. The JSON handler also enforces a **16 KB**
  content-length ceiling. Keep payloads per-section.

### 5.5 Error responses

| Status | Body | Meaning |
|---|---|---|
| `401` | (challenge) | Auth required/failed on a mutating route. |
| `404` | `Not found` | Unknown route. |
| `413` | `{"error":"update too large"}` | `POST /config` body exceeded `CONFIG_BUFFER_SIZE`. |
| `400` | `{"error":"<reason>"}` | `POST /preset` body invalid (§5.6). |

### 5.6 Default DMX preset

A sparse map of DMX channel → value that the device feeds to its devices **as if
a console had sent it** whenever no Art-Net is coming in. Stored separately from
the config (`/config/preset.json`), so it has its own endpoints and never needs a
reboot.

- **Format:** a JSON object `{"<channel>": <value>, ...}`, e.g. `{"1": 33, "2": 11}`.
  Keys are decimal channel numbers `"1"`–`"512"` (digits only, no leading zeros);
  values are integers `0`–`255`. Channels not listed are `0`. `{}` = no preset.
  Any invalid entry rejects the whole body with `400` (the stored preset is kept).
  `GET /preset` returns the listed channels in ascending order.
- **When it applies:** while a preset exists and Art-Net is silent — from boot
  until the first Art-Net frame on the node's universe (including while WiFi is
  still connecting or the setup portal is up), and again after **5 s** without a
  frame. The next frame hands control back to the console immediately.
- **Which devices:** before the first frame since boot, every device. After a
  console has been heard, only devices with `blackout: true` get the preset (it
  replaces their blackout); devices with `blackout: false` keep holding their
  last value. With no preset, blackout behaves exactly as before.
- **Live changes:** a preset saved or cleared while it's active is re-sent at once.

## 6. Config JSON schema

The `GET /config` body and the `POST /config` body share one envelope. `info` is
**output-only** (added by the API on `GET /config`; never read back or persisted).
`_needReboot` is **output-only**. All other top-level keys are read/write.

### 6.1 Envelope (top level)

| Key | Type | R/W | Default | Notes |
|---|---|---|---|---|
| `configVersion` | int | r/w | `1` | `CONFIG_SCHEMA_VERSION`. Written as the current constant; on read, missing → `1`. Migration hook only — no migrations defined yet. |
| `_needReboot` | bool | **out** | — | Server's pending-change flag (`_dirty`). Set by any applied update; **not persisted**; resets to `false` on boot. The UI uses it to show/clear its reboot banner. |
| `host` | string | r/w | board default | Device name (mDNS/NetBIOS, `<host>.local`). Practical max **31** chars (UI-enforced). |
| `universe` | int | r/w | `0` | Art-Net universe the node listens on. `≥ 0`. |
| `hw` | object | r/w | see §6.2 | Hardware/advanced settings. |
| `dmx` | array | r/w | `[]` | DMX output devices (§6.3). Whole-array, index-based, capped at `info.max_dmx_devices`. |
| `info` | object | **out** | — | Runtime identity/health (§6.5). Present in `GET /config` (nested) and as the `GET /status` body. |

### 6.2 `hw` object

| Key | Type | Default | Notes |
|---|---|---|---|
| `freq` | int | board (`DEFAULT_PWM_FREQ`, e.g. 600) | PWM frequency (Hz). |
| `ledPin` | int | board (`LED_PIN`) | Status-LED GPIO. |
| `buttonPin` | int | board (`DEFAULT_BUTTON_PIN`) | Config-button GPIO. |
| `longPressDelay` | int | board (ms) | Long-press duration that triggers WiFi reset (ms). |
| `wifiPowerSave` | bool | `false` | `false` = WiFi radio always on (lowest Art-Net latency/jitter, tightest multi-device sync); `true` = re-enable modem sleep to save power. Missing key → `false`. |
| `authEnabled` | bool | `false` | Enables HTTP Basic auth (§5.2). |
| `authUser` | string | `""` | Basic-auth username (used only if `authEnabled`). |
| `authPass` | string | `""` | Basic-auth password (used only if `authEnabled`). **Write-only** (v2.0.0): responses always redact it to `""`; sending `""` or omitting the key leaves the stored password unchanged — send a non-empty value to change it. To stop requiring a password, disable `authEnabled`. |

Pin/freq defaults are **board-specific** (set in `Config::Config()` from board
macros), not fixed constants.

### 6.3 `dmx[]` entry

| Key | Type | Default | Used by types | Notes |
|---|---|---|---|---|
| `channel` | int | `0` | all | Start DMX channel (DMX_EFFECT: its single effect-select input channel). UI range **1–512**. |
| `type` | enum string | `DISABLED` | — | See §6.4. |
| `pin` | int | board (STRIP on ESP8266: `3`) | BINARY, DIMMER, SERVO, STRIP | Output GPIO. For STRIP see the validation rules below. |
| `level` | `"HIGH"`/`"LOW"` | `"LOW"` | BINARY, DIMMER | Active level. Any value other than (case-insensitive) `"high"` reads as `LOW`. |
| `threshold` | int | `127` | BINARY | On/off threshold, `0–255`. |
| `pulse` | int | `10` | DIMMER | Strobe pulse length. |
| `multiplier` | int | `1` | DIMMER | Strobe period multiplier. |
| `blackout` | bool | `true` | all (except DISABLED in UI) | Black out this device on DMX-signal loss (~5 s). |
| `length` | int | `60` | STRIP | LED count; clamped to `1–300` on input. Always serialized. |
| `colorOrder` | string | `"GRB"` | STRIP | One of `RGB`,`RBG`,`GRB`,`GBR`,`BRG`,`BGR`; missing/unknown reads as `GRB`. Always serialized. |
| `effects` | object | omitted | STRIP, DMX_EFFECT | Per-effect parameter overrides `{ "<effectId>": { "<paramKey>": <int> } }` (e.g. `{"fire":{"sparking":60}}`). Integer values only (others are ignored); serialized only when non-empty. Values are clamped to each parameter's range at use time. |

**STRIP validation (server-side, on every config parse).** A STRIP entry that
breaks a rule is silently downgraded to `DISABLED` (the rest of the config is
kept): (1) more strips than the chip allows (ESP8266 1, ESP32 8, ESP32-S2/S3 4);
(2) ESP8266: `pin` not in {1,2,3} (a STRIP without `pin` gets `3`); other chips:
`pin` not an output-capable, non-flash/PSRAM GPIO (ESP32: 0-5, 12-19, 21-23, 25-27,
32-33; S2: 0-21, 33-45; S3: 0-21, 38-48); (3) `pin` equals `hw.ledPin` or `hw.buttonPin`;
(4) `pin` equals the pin of another enabled pin-driving device (REPEATER and
DMX_EFFECT have no pin; for two strips the later one loses); (5) ESP8266: `pin` 2
while a REPEATER or DMX_EFFECT is configured (both own the DMX UART, TX = GPIO2).
Boards without strip support (Sonoff) also downgrade STRIP to `DISABLED`.

**DMX_EFFECT validation (server-side).** If any REPEATER is configured, every
DMX_EFFECT entry is downgraded to `DISABLED` (the REPEATER owns the DMX output).
Any number of DMX_EFFECT entries may coexist - they share one DMX output and each
writes only its own effect's channels. Boards without a DMX port (Sonoff) also
downgrade DMX_EFFECT to `DISABLED`.

Fields not used by a given `type` are still stored/round-tripped; the UI simply
hides them.

### 6.4 `DmxType` (device type) wire strings

| Wire string | Meaning | Notes |
|---|---|---|
| `BINARY` | Relay (on/off via `threshold`) | **Canonical.** `RELAY` is accepted on input as an alias but always **serialized back as `BINARY`**. |
| `DIMMER` | PWM dimmer (2 channels: level + strobe) | |
| `SERVO` | DMX→servo pulse-width | |
| `REPEATER` | Art-Net→DMX512 gateway (full universe) | |
| `STRIP` | Addressable LED strip with built-in effects | Uses `length`, `colorOrder`, `effects`, `pin`. |
| `DMX_EFFECT` | Built-in effects rendered onto the DMX512 output | Uses `channel` (input: its value selects the effect, `0` = off), `effects`, `blackout`. Shares the REPEATER's DMX port; can't coexist with a REPEATER. |
| `DISABLED` | No output | Unrecognized values map here. |

### 6.5 `info` object (output-only)

Populated fresh per request. Nested under `info` in `GET /config`; the **body** of
`GET /status` (which also adds `_needReboot`).

| Key | Type | Notes |
|---|---|---|
| `id` | string | Chip ID. |
| `chip` | string | Architecture (e.g. `ESP32`, `ESP8266`). |
| `version` | string | Firmware version. |
| `built` | string | Build timestamp. |
| `max_dmx_devices` | int | Max `dmx[]` entries: **8** (ESP32) / **4** (ESP8266). |
| `ssid` | string | Connected SSID. |
| `rssi` | int | WiFi RSSI (dBm). |
| `uptime` | int | Milliseconds since boot. |
| `free_heap` | int | Free heap bytes. |
| `dmx_dropped_writes` | int | DMX-port writes dropped on lock timeout since boot. **Optional** — absent on builds without a DMX port (sonoff) and on firmware < 2026.2 w/ contract < 2.0.0. |
| `ota` | bool | Whether OTA `/update` is compiled in. UI hides the OTA link when `false`. |
| `strip_effects` | array | **Optional** (absent on builds without strip support, e.g. sonoff). Effect catalogue in registry order: `{value, id, name, params:[{key,label,min,max,default}]}`. `value` is the DMX effect-select value; `id` is the key used in `dmx[].effects`. The web UI renders effect settings from this. |
| `strip_pins` | int[] | **Optional.** Allowed STRIP GPIOs where restricted (ESP8266: `[3,2,1]`). Omitted on the ESP32 family (see the per-chip ranges in the validation rules). |
| `max_strips` | int | **Optional.** Max STRIP devices on this chip (ESP8266 1). Present with `strip_effects`. |
| `preset_channels` | int | **Optional** (firmware with preset support). Number of channels in the default DMX preset (§5.6); `0` = none. |
| `preset_active` | bool | **Optional.** `true` while the default preset is driving the devices (no Art-Net). |
| `dmx_effects` | array | **Optional** (absent on builds without a DMX port, e.g. sonoff). DMX_EFFECT catalogue, same shape as `strip_effects`. Its `value`s are numbered **independently** of strip effects and are equally permanent (never renumbered or reused). |
| `artnet_packets` | int | **Optional** (firmware with contract ≥ 2.4.0). Art-Net/UDP datagrams read since boot (any opcode, any universe, incl. ArtPoll and non-Art-Net). |
| `artnet_frames` | int | **Optional.** ArtDmx frames for the configured universe received since boot. |
| `artnet_dispatched` | int | **Optional.** Frames actually sent to the devices. At most one per main-loop pass: the newest frame received in that pass. |
| `artnet_coalesced` | int | **Optional.** Frames dropped because a newer one arrived in the same loop pass (`artnet_frames` − `artnet_dispatched`, ± one pending). Growth here is normal under load; it means the node is skipping stale frames instead of lagging behind. |
| `artnet_max_drain` | int | **Optional.** Most datagrams read in a single loop pass since boot (capped at 32). Values near the cap mean the receive queue backed up. |

## 7. UI / UX specification (configuration SPA)

The SPA is served at `/` (Preact). On mount it loads `GET /config`; it then polls
`GET /status` every **5 s**. This section is detailed enough to reconstruct an
identical UX with any framework.

### 7.1 Information architecture (top → bottom)

1. **Reboot banner** — shown only while `_needReboot` is true: text *"Changes need
   a reboot to take effect."* + a **Reboot now** button (→ `POST /reboot`).
2. **Header** (compact, single row): a round badge icon on the **left**; to its
   right the title **"ArtNet Node"** and, beneath it, the device's
   **`<host>.local` as a hyperlink** to `http://<host>.local/` (a muted "—" when
   `host` is empty). No version or "Configuration" text here.
3. **Status line**: `Up <uptime> · <KB> free[ · <rssi> dBm]` (rssi omitted if 0).
4. **Tabs**: `General` · `Devices` · `Preset` · `System`. A tab shows a small
   **dot** when that section has unsaved edits (not tracked for `Preset`).
5. **Active section body** (per §7.3).
6. **Footer**: three tiles — `info.id`/chip, `info.ssid`/"Network",
   `info.version`/"Firmware".
7. **Toasts** (transient messages) and **confirmation modals** overlay as needed.

**Loading state:** header + centered *"Loading…"*. **Load-error state:** header +
*"Couldn't load configuration: &lt;message&gt;"* + a **Retry** button.

### 7.2 State & save model

- **`draft`** = the editable working copy (survives tab switches). **`saved`** =
  the last-persisted baseline. A section is **dirty** when its `draft` slice
  differs from `saved` (deep compare).
- Edits call `patch(partial)` which merges into `draft` only (never auto-saves).
- Each section has its own **Save** button: it `POST`s **only that section's**
  keys, then re-`GET`s `/config`, updates `saved` + `info` + `needReboot`, and
  shows a toast. A `busy` flag disables controls during a save.
- **Save button label/state:** reads **"Save"** when dirty, **"Saved"** when
  clean; disabled when `busy` or not dirty (Devices is also disabled when the
  list is empty).
- **Save toast:** *"Saved"*, or *"Saved — reboot required"* when the result has
  `_needReboot`. Errors show the error text (e.g. *"Unauthorized — HTTP auth is
  enabled"*, *"Config update too large to save"*).

### 7.3 Sections — fields → config keys → save payload

**General** → saves `{host, universe}`

| Control | Key | Notes |
|---|---|---|
| Hostname (text, maxlen 31) | `host` | Hint: *"Reachable as `<host>.local`"* (live), or a prompt when empty. |
| Art-Net universe (number, min 0) | `universe` | |

**Devices** → saves `{dmx: [all cards]}`

- Hint: *"Up to `<max>` device(s). Saving replaces the whole list."*
  (`max = info.max_dmx_devices`).
- If the list is empty, show a warning that the API can't store an empty list —
  add a device or set one to `DISABLED` instead of removing the last.
- **+ Add device** (disabled at `max`); each card has **Remove**.
- New-device defaults: `{channel:1, type:"BINARY", pin:2, level:"HIGH",
  multiplier:1, pulse:10, threshold:127, blackout:true}`.
- **Per-card controls** (type-driven visibility):

  | Control | Key | Shown for types |
  |---|---|---|
  | Type (select) | `type` | always — options `BINARY, DIMMER, SERVO, REPEATER, DISABLED` |
  | Start channel (number 1–512) | `channel` | always |
  | GPIO pin (number ≥0) | `pin` | BINARY, DIMMER, SERVO |
  | Active level (HIGH/LOW) | `level` | BINARY, DIMMER |
  | On/off threshold (0–255) | `threshold` | BINARY |
  | Strobe pulse (≥0) | `pulse` | DIMMER |
  | Strobe multiplier (≥1) | `multiplier` | DIMMER |
  | "Blackout on DMX signal loss" (checkbox) | `blackout` | all except DISABLED |
  | LED count (number 1–300, default 60) | `length` | STRIP |
  | Colour order (select RGB/RBG/GRB/GBR/BRG/BGR, default GRB) | `colorOrder` | STRIP |
  | Effect settings (collapsible group) | `effects` | STRIP, DMX_EFFECT |

  **STRIP rules.** `STRIP` appears in the Type select only when
  `info.strip_effects` is present. The GPIO pin is a `<select>` of
  `info.strip_pins` when present (switching a card to STRIP sets the pin to
  `strip_pins[0]`), otherwise a number input.
  The `STRIP` type option is disabled on other cards once `info.max_strips`
  STRIP devices exist; a warning is shown if the list already exceeds it.
  The **Effect settings** group has one sub-section per `strip_effects` entry,
  headed *"<name> — DMX value <value>"*, with one number input per param
  (`min`/`max` from the descriptor, placeholder = `default`). On edit, only
  values that differ from the default are kept in `effects`; empty effect
  objects are dropped (and `effects` is omitted when empty).

  **DMX_EFFECT rules.** `DMX_EFFECT` appears in the Type select only when
  `info.dmx_effects` is present. Its channel field is labelled *"Input
  channel"*; it has no GPIO/level fields. Its **Effect settings** group is the
  same component as STRIP's, driven by `info.dmx_effects`. When the list holds
  both a REPEATER and a DMX_EFFECT, a section warning says the firmware will
  disable the DMX_EFFECT devices.

**Preset** → `GET`/`POST /preset` (§5.6), independent of the config `draft`

- Loads `GET /preset` on mount; the section stays mounted (hidden) across tab
  switches so unsaved rows survive. Load error → warning (*"This firmware may not
  support presets"*) + **Retry**.
- Hint explains when the preset applies (power-on until the first packet, also
  while WiFi is down, and after 5 s of silence; unlisted channels 0; devices with
  blackout off keep their last value once a console was heard; no reboot).
- Status line: *"No preset saved — devices black out on DMX silence as usual."* /
  *"Active now: no Art-Net is coming in."* (`info.preset_active`) / *"Standing by:
  live Art-Net is in control."*
- Rows of **DMX channel** (1–512) + **Value (0–255)** + remove ✕, sorted by
  channel on load. Client-side validation (range, integers, no duplicate
  channels) shows the first error and disables Save.
- **+ Add channel** (next channel after the highest listed) and **Capture current
  input** (`GET /dmx-input` → replaces the rows with the last frame's non-zero
  channels, toast *"Captured N non-zero channels — review, then Save"*; toast
  error when `received` is false). Capture doesn't save by itself.
- **Save preset** (*"Save preset"*/*"Saved"*) → `POST /preset` with all rows, then
  re-`GET /preset`; toast *"Preset saved"* or the server's `error` text.
  **Clear preset** (danger confirm modal *"Clear the default preset?"*) →
  `POST /preset {}`; toast *"Preset cleared"*.

**System** → three groups:

- **Firmware** (only when `info.ota === true`): an **"Open firmware updater"**
  link → `/update`.
- **Advanced** (collapsible `<details>`; open state persists across tab switches)
  → saves `{hw}`. Warning that wrong pins/freq can brick or lock out. Controls:

  | Control | Key | Notes |
  |---|---|---|
  | PWM frequency (number, min 100) | `hw.freq` | Hz |
  | Button long-press (number, min 500, step 500) | `hw.longPressDelay` | ms (resets WiFi) |
  | Status LED pin (number ≥0) | `hw.ledPin` | |
  | Button pin (number ≥0) | `hw.buttonPin` | |
  | "WiFi power saving (higher latency)" (checkbox) | `hw.wifiPowerSave` | Hint: off = lowest Art-Net latency / tightest sync; on = save power |
  | "Require HTTP authentication for changes" (checkbox) | `hw.authEnabled` | When checked, reveals Username/Password (`hw.authUser`/`hw.authPass`) + a warning. Password field is blank on load (server redacts it); leaving it blank keeps the current password. |

- **Power & WiFi**: **Reboot** (confirm modal *"Reboot device?"* → `POST /reboot`)
  and **Reset WiFi** (danger confirm modal *"Reset WiFi?"* → `POST /reset-wifi`).

### 7.4 Behaviors & rules

- **Reboot banner auto-clears**: the 5 s `/status` poll updates `needReboot`;
  once the device reports `_needReboot:false` (after it actually reboots), the
  banner disappears without user action.
- **Destructive actions** (Reboot, Reset WiFi) always go through a confirmation
  modal first.
- **Auth**: a `401` from any mutating call surfaces as an "Unauthorized" toast.
- **OTA link visibility** is driven solely by `info.ota`.
- **Visual system**: the look is defined by the shared `style.css` (the same
  design as the captive portal) and must be reused; this contract does not
  re-specify CSS.

## 8. Source-of-truth pointers

| Concern | Files |
|---|---|
| REST endpoints, auth, `info` | `src/net/webApi.cpp` |
| Default preset (format, when it applies, storage) | `src/core/dmxPreset.h`, `src/core/presetFallback.h`, `src/presetStore.{h,cpp}`, `src/app/app.cpp` (`serviceDevices`) |
| Config envelope (load/save/update/stage) | `src/config.cpp`, `src/config.h` |
| Config model + JSON codec | `src/core/configModel.h`, `src/core/configCodec.h` |
| Device-type enum + wire strings | `src/core/dmxTypes.h` |
| OTA wiring (`/update`, `DISABLE_OTA`) | `src/app/app.cpp` |
| SPA | `web/src/app.tsx`, `web/src/api.ts`, `web/src/types.ts`, `web/src/components/**` |

## 9. Quick reference for client authors

1. `GET /config` once for the full state (incl. `info.max_dmx_devices`,
   `info.ota`).
2. To change settings, `POST /config` with **only the section(s)** you changed;
   for `dmx`, send the **whole array**. Expect **`202`**; then re-`GET /config`
   (~500 ms later) to confirm and read `_needReboot`.
3. Poll `GET /status` for health and to detect when a reboot has completed
   (`_needReboot` flips back to `false`).
4. `POST /reboot` / `POST /reset-wifi` for lifecycle; both reply, then act.
5. If `hw.authEnabled`, send Basic-auth on all mutating calls (handle `401`).
6. Treat unknown response fields as forward-compatible additions (ignore them).

## 10. Changelog

> Append-only, newest first. One entry per contract-version bump. Tag each
> `Compatible` or `Breaking`. See §4 for when an entry is required.

### 2.4.0 — 2026-12-04 — `Compatible`

- New optional `info` keys `artnet_packets`, `artnet_frames`,
  `artnet_dispatched`, `artnet_coalesced`, `artnet_max_drain` (§6.5):
  Art-Net receive diagnostics. Firmware now drains the UDP queue every loop
  pass and applies only the newest frame. No other change to endpoints,
  schema or the SPA.

### 2.3.0 — 2026-11-29 — `Compatible`

- **Default DMX preset** (§5.6): new endpoints `GET /preset`, `POST /preset`
  (auth-gated, `202`/`400`, live, no reboot) and `GET /dmx-input`; new optional
  `info` keys `preset_channels`, `preset_active` (§6.5). With no preset saved,
  behaviour is unchanged.
- SPA: new `Preset` tab (§7.1, §7.3).

### 2.2.0 — 2026-11-25 — `Compatible`

- **New device type `DMX_EFFECT`** (built-in effects rendered onto the DMX512
  output) in §6.4; its effect parameters reuse `dmx[].effects` (§6.3). Disabled
  server-side when a REPEATER is configured; several may coexist.
- New optional `info` key `dmx_effects` (§6.5), same shape as `strip_effects`,
  with its own permanent value numbering (first effect: `blink` = 1).
- STRIP rule (5) now also applies with a DMX_EFFECT configured (ESP8266 GPIO2).
- SPA: DMX_EFFECT device card + REPEATER conflict warning (§7.3).

### 2.1.0 — 2026-11-24 — `Compatible`

- **New device type `STRIP`** (addressable LED strip with effects) in §6.4.
- New optional `dmx[]` keys `length`, `colorOrder`, `effects` (§6.3); old configs
  parse with defaults (`60`, `GRB`, none). Server-side STRIP pin/count validation
  downgrades offending entries to `DISABLED`.
- New optional `info` keys `strip_effects`, `strip_pins`, `max_strips` (§6.5);
  SPA STRIP device card with discovered effect settings (§7.3). On the ESP32
  family STRIP pins are limited to output-capable, non-flash/PSRAM GPIOs.
  Switching a card to STRIP always selects `strip_pins[0]` and the card warns
  when the pin equals `hw.ledPin`/`hw.buttonPin`.

### 2.0.0 — 2026-07-16 — `Breaking`

- **`hw.authPass` is write-only** (security fix): `GET /config` now always returns
  `""` for it; an empty/omitted `authPass` in `POST /config` means "unchanged".
  Previously the plaintext password was readable by any LAN client via the
  unauthenticated `GET /config`.
- **`POST /config` oversized body now returns `413`** (was `500`). The body
  `{"error":"update too large"}` is unchanged.
- `GET /config` responses are now compact JSON (previously pretty-printed) —
  shape-identical, whitespace only.
- **Host-header validation** on every route (incl. `/update`): unknown `Host`
  values get `403`. Clients using the device IP, `<host>`, or `<host>.<label>`
  (a single trailing label, e.g. `.local`/`.lan`) names are unaffected.
- Added optional `info.dmx_dropped_writes` (additive) — DMX-port writes dropped
  on lock timeout since boot; absent on builds without a DMX port.
- `Compatible`: the firmware now sanity-checks user-supplied GPIO numbers
  (`hw.ledPin`, `hw.buttonPin`, `dmx[].pin`); invalid pins are rejected and the
  previous value kept (device entries with an invalid pin become `DISABLED`).
  Valid payloads are unaffected.

### 1.0.0 — 2026-06-16 — `Compatible` (baseline)
Initial contract. Documents the REST API and configuration SPA as of firmware
**2026.2.x**: endpoints `GET/POST /config`, `GET /status`, `POST /reboot`,
`POST /reset-wifi`, `GET /heap`, `/update`; the config envelope incl.
`hw.wifiPowerSave` and `info.ota`; `DmxType` wire strings; and the three-tab SPA
(General/Devices/System) with its save semantics and reboot-banner polling. The
config envelope carries no saved-WiFi-networks list — WiFi is configured only via
the captive portal + `POST /reset-wifi` (out of scope, see §1).

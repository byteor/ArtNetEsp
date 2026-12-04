# LED Strip Device with Effect Plugins — Design

Date: 2026-11-24 · Status: draft for approval

## 1. Intent

Bring the addressable-LED-strip effects from the older sibling project
(`/Users/andvas/Projects/tinker/ArtNetEsp/src/strip/` — `Fire`, `Spark`,
`Wonder`, plus the `DmxStrip` device in `src/device/strip.h`) into this
firmware as a first-class, configurable device type. In the old project the
strip was a one-off for a Christmas show: Wonder hardcoded, 100 LEDs, GRB,
GPIO3, two LED libraries. Here it should be a reusable building block for
community-theater shows: wire up any WS2812-style strip, configure it from the
web UI, and pick an effect from QLC+ with one DMX channel.

## 2. Goals

1. New device type `STRIP` (a new `core::DmxType` value), configured per
   device with three strip parameters:
   - **length** — number of LEDs, 1–300.
   - **output pin** — GPIO driving the strip data line.
   - **color order** — byte order the strip expects: one of `RGB`, `RBG`,
     `GRB`, `GBR`, `BRG`, `BGR`.
2. **Effects are plugins.** Each effect is a self-contained unit that
   registers itself in a single effect registry. Adding an effect = adding its
   files + one registry entry; no edits to the device, factory, or web UI code.
3. **Effects are discoverable.** The firmware reports the registered effects
   (id, name, DMX value, and their configurable parameters with types/ranges/
   defaults) over the REST API, and the web UI renders effect settings from
   that description instead of hardcoding them.
4. **Permanent DMX values.** Each effect owns a fixed DMX value on the strip's
   channel. Values are assigned sequentially as effects are added and **never
   change or get reused**, so a QLC+ show file keeps working across firmware
   versions. Initial assignment: `1 = Fire`, `2 = Spark`, `3 = Wonder`; the
   next effect added gets `4`.
5. **Separate effects README** (`docs/STRIP_EFFECTS.md`): what each effect
   looks like, its DMX value, and every config parameter with default/range;
   plus a short "how to add an effect plugin" section (including the
   never-renumber rule).
6. Works on **both ESP8266 and ESP32** boards (excluded on Sonoff boards like
   other non-relay features).
7. **One LED library: NeoPixelBus only.** FastLED is dropped (see §5.3).

## 3. Non-goals

- No master-brightness or speed DMX channel — the strip uses exactly **one**
  DMX channel (owner decision).
- No crossfades/transitions between effects.
- No Wonder step-jumping (the old `100 + N` "start at step N" values are
  dropped — owner confirmed it was not used for music sync).
- No compatibility with the old firmware's DMX mapping (old: any 1–99 = on
  Wonder). *My call:* old show files must reprogram the cue to value `3`;
  `STRIP_EFFECTS.md` carries a one-line migration note.
- No RGBW strips, no clocked strips (APA102/SK9822), no non-800 kHz chips.
  WS2812/WS2812B/SK6812-RGB class only.
- No live pixel mapping of Art-Net data onto the strip (that would be a
  different device type later).
- No runtime-loadable plugins — "plugin" means compile-time registration.

## 4. Anti-goals (would make this a failure even if it "works")

- Renumbering an existing effect's DMX value, or reusing a retired one.
- Strip output that visibly glitches when WiFi/Art-Net traffic is busy
  (ruled out the ESP8266 bit-bang method — see §5.4).
- Breaking the REST/config compatibility contract (`docs/API_UX_DESIGN.md`
  §3): everything here is additive.
- Changing the look/timing of the three ported effects. They must stay as
  close as practical to what ran on stage (§6.3).
- Starving the Art-Net receive / web server on ESP8266 (RAM, loop time).

## 5. Decisions already made

### 5.1 DMX behavior (one channel)

| Channel value | Behavior |
|---|---|
| `0` | Strip off (all LEDs black). |
| an assigned effect value (`1`, `2`, `3`, …) | Run that effect. Selecting a different value switches **instantly** and the new effect **restarts from its beginning**. Re-sending the same value does nothing (no restart). |
| any unassigned value | Strip off (blank) — makes a mistyped QLC+ value obvious. |

- **DMX silence:** the standard base-class behavior — after 5 s with no frame
  the device does `set(channel, 0)` (strip off), unless the per-device
  `blackout` flag is `false`. Same as every other device (Gotcha #10).
- **Button short-press (`flip()`):** toggles off ↔ on; "on" resumes the last
  selected effect (restarted). If no effect was ever selected, flip-on selects
  the lowest-numbered registered effect. Sets `manualOverride` like other
  devices.
- `channelCount()` = 1.

### 5.2 Effect settings live in config, not DMX

Each plugin declares its tunable parameters (name, type, min, max, default).
Defaults equal the values currently hardcoded in the old project, so an
unconfigured strip looks exactly like the old one. Settings are stored per
strip device in config (§7.2) and applied at boot / on reboot after a config
change (same "reboot to apply" model as other device settings).

### 5.3 NeoPixelBus only, no FastLED

FastLED is only used for helpers in the old code: `random8`/`random16`,
`HeatColor()` (Fire), `CRGB` named colors (Wonder), and the `EOrder` enum.
These are replaced by small platform-free helpers in `src/core/` (natively
tested). FastLED is also unsuitable as the output driver because its pin is a
compile-time template parameter, while ours is runtime config.

Color order is applied in software when copying the effect's RGB frame to the
NeoPixelBus buffer (as the old `translateColor()` did), so the NeoPixelBus
feature is fixed (`NeoRgbFeature`) and color order is a runtime setting.

### 5.4 Pin constraints per platform

- **ESP32 / S2 / S3:** any valid output GPIO, using NeoPixelBus's RMT method
  with the pin given at runtime. Several strips per board are allowed (up to
  `MAX_DMX_DEVICES`), limited by available RMT channels on the chip variant —
  config validation must reject more strips than the variant has RMT TX
  channels (builder to look up per variant: classic ESP32 8, S2 4, S3 4).
- **ESP8266:** only the hardware-assisted methods are allowed, because the
  any-pin bit-bang method glitches under WiFi load:
  - `GPIO3` (RX) — DMA method — **default**.
  - `GPIO2` — UART1 method.
  - `GPIO1` (TX) — UART0 method; takes over the serial log (document this).
  Any other pin is rejected by config validation (same mechanism as the
  existing invalid-GPIO rejection, commit `7cf8c4c`). **At most one strip per
  ESP8266 board.**
- **Pin clashes (*my call*), all platforms:** validation rejects a strip pin
  equal to `hw.ledPin` or `hw.buttonPin`, or to another device's `pin`. On
  ESP8266 it also rejects a GPIO2 strip when a `REPEATER` is configured
  (ESPDMX transmits on UART1/GPIO2). Note GPIO2 is `LED_BUILTIN` on
  `d1_mini`/`nodemcuv2`/`heltec_wifi_kit_8`, so on those boards GPIO2 is only
  usable if the status LED is moved; GPIO3 (DMA) disables serial RX — both
  documented in `STRIP_EFFECTS.md`.
- Since the pin is runtime config but NeoPixelBus methods are template types,
  the strip output needs a small runtime-selected wrapper over the few
  concrete `NeoPixelBus<…>` instantiations (one per allowed ESP8266 method;
  RMT on ESP32). Exact shape is the builder's call.

### 5.5 Board/feature gating

New `FEATURE_STRIP` flag in `src/boards/features.h`: `0` on
`BOARD_SONOFF_BASIC`/`BOARD_SONOFF_S31`, `1` elsewhere. NeoPixelBus is added
to `lib_deps` for all non-Sonoff envs (and `lib_ignore`d / absent on Sonoff).
Device header, factory `case`, and effect plugin code are wrapped in
`#if FEATURE_STRIP` per Gotcha #4.

## 6. Architecture

### 6.1 Layers

- **`src/core/strip/`** (platform-free, natively unit-tested — Phase 5
  binding rule):
  - `effect.h` — the plugin interface. An effect renders into a plain RGB
    frame buffer (`uint8_t[3 * length]` or a tiny `Rgb` struct array) given
    the frame number / elapsed time; no Arduino, no NeoPixelBus, no
    `millis()`. Randomness through an injected/seedable RNG so tests are
    deterministic.
  - `effectRegistry.h` — the single static table of plugins: `{ dmxValue, id
    (stable wire string, e.g. "fire"), display name, parameter descriptors,
    factory }`. This is the only file touched to register a new effect.
  - `color.h` — RGB helpers, `heatColor()`, named colors, `random8/16`
    equivalents, color-order permutation.
  - `fire.*`, `spark.*`, `wonder.*` — the ported effects.
- **`src/device/strip.{h,cpp}`** — `LedStrip : Device`. Owns the NeoPixelBus
  output wrapper, the currently active effect instance, the frame timer, and
  the DMX-value → effect lookup. Only the **active** effect is instantiated
  (created on selection, destroyed on switch) to keep ESP8266 RAM low.
- **`src/app/deviceFactory.cpp`** — new `#if FEATURE_STRIP` `case`.
- **Config / REST / web UI** — §7.

### 6.2 Frame timing

`LedStrip::tick()` (called every `App::loop()`) advances the active effect and
pushes a frame to the strip when the frame interval has elapsed, then calls
the base `Device::tick()` for silence handling. Rendering must stay
non-blocking.

### 6.3 Fidelity of the ported effects

- Frame interval: **~54 ms, a fixed constant, not configurable** (*my
  call*). Old code: `BASE_TIME_UNIT_MS = 265*4 = 1060` ÷ `FRAMES_PER_UNIT =
  20` = 53, checked with `millis() > timer + 53`, so ~54 ms actually ran. The
  old `setTimeUnit()` was dead (and buggy), so nothing ever changed it.
- **Fire** (hot-coal flames, from `Fire.cpp`): keep the flame model, constants
  (`SPARKLING 40`, `NUM_FLAMES 60`, flame width 4–10, `ANIMATION_LENGTH 128`,
  heat 20–150) as parameter defaults, and `HeatColor` mapping (reimplemented
  to match FastLED's output).
- **Spark** (random twinkles, from `Spark.cpp`): `NUM_SPARKS 30`,
  `SPARKLING 240`, animation length 4, brightness 2–255 as defaults.
- **Wonder** (from `Wonder.cpp`): the **11-step** sequence built in
  `setUpElka()` (`totalSteps = 11`; `MAX_STEPS 32` is only array capacity) —
  chase, fade-in to green, blue, red with brightness pulses, yellow, white
  dim-down, then sparkle — is preserved as its built-in choreography, one
  step = 20 frames (~1.08 s). Selecting Wonder plays from step 1 **once**
  (~12 s) and then **holds the final sparkle step forever** (owner
  confirmed: this is what ran on stage; it does not loop back). Its tunables
  (chase count, width, speed, spark count/chance) become parameters with
  today's values as defaults; the step script itself stays code, not config.
  *Builder's call (settled):* the out-of-bounds `chaseColor[5]` write and the
  unused random chase-color loop are dropped; the five fixed chase colors
  stay.
- The old global `brightness`/`minBrightness` (255/20) is kept per effect as
  in the old code, not exposed as a strip-level DMX control.
- Old-code bugs found while porting (e.g. dead `setTimeUnit`, `numLeds >
  MAX_NUM_LEDS` overflow) are fixed only where fixing them doesn't change
  what's visible; otherwise note them in the effects README.

## 7. Interfaces

### 7.1 Discoverability (REST)

Additive `info.strip_effects` array in `GET /config` (and therefore
available to the SPA on load), present only on builds with
`FEATURE_STRIP`:

```json
"strip_effects": [
  { "value": 1, "id": "fire", "name": "Fire",
    "params": [ { "key": "sparking", "type": "int", "min": 0, "max": 255, "default": 40 }, ... ] },
  { "value": 2, "id": "spark", "name": "Spark", "params": [ ... ] },
  { "value": 3, "id": "wonder", "name": "Wonder", "params": [ ... ] }
]
```

Also add `info.strip_pins` (allowed strip GPIOs on this build; on ESP32 may
be omitted/`null` meaning "any valid GPIO") and `info.max_strips` so the UI
can enforce §5.4 limits. Exact key names are the builder's call, but they
must be documented.

### 7.2 Config schema (`dmx[]` entry, additive)

Reuse existing `channel`, `type` (`"STRIP"`), `pin`, `blackout`. Add:

| Key | Type | Default | Notes |
|---|---|---|---|
| `length` | int | `60` | 1–300. |
| `colorOrder` | string | `"GRB"` | One of the six permutations; unknown → `GRB`. |
| `effects` | object | `{}` | Per-effect settings keyed by effect `id`: `{"fire": {"sparking": 40}, ...}`. Missing effects/keys → plugin defaults; unknown keys ignored but round-tripped is **not** required. Out-of-range values clamped. |

Default `pin` for a new STRIP device = `3` on ESP8266.

`CONFIG_BUFFER_SIZE` is 2048 on ESP8266: the `effects` object must stay
small. The UI only sends params that differ from defaults; the builder must
check a full ESP8266 config (4 devices incl. one fully-customised strip) fits.

### 7.3 Web UI

`STRIP` added to the type list in `DeviceCard.tsx`. Fields: channel, pin
(select from `info.strip_pins` on ESP8266, number input on ESP32), length,
color order (select), blackout, then a collapsible "Effects" group rendering
one sub-section per entry in `info.strip_effects` (showing its DMX value
prominently so the operator knows what to program in QLC+) with inputs
generated from its `params`. No effect-specific UI code.

### 7.4 Contract/docs updates (same change)

- `docs/API_UX_DESIGN.md`: new type, new `dmx[]` keys, new `info` keys, UI
  section; bump contract **minor** version, `Compatible` changelog entry.
- `docs/STRIP_EFFECTS.md` (new): per-effect description, permanent DMX value
  table, parameters, wiring notes (ESP8266 pins, GPIO1 serial caveat, 5 V
  level/power notes), how to add a plugin.
- README: device-type list + link to `STRIP_EFFECTS.md`; TODO item
  "DMX: NeoPixel strip (new type)" ticked.
- AGENTS.md: §3 layout, §6 device table, Gotcha #4 (`FEATURE_STRIP`).

## 8. Verification

- Native tests (`pio test -e native`): color helpers (incl. `heatColor` vs
  known FastLED outputs), color-order permutation, registry invariants —
  **a golden test pinning `fire=1, spark=2, wonder=3`** and asserting values
  are unique and ids unique (so renumbering fails CI), DMX value → effect
  selection, config codec round-trip for the new keys, and deterministic
  per-effect frame snapshots with a fixed seed.
- Firmware matrix per Gotcha #12: `d1_mini_oled`, `esp32-devkitc-v4`,
  `sonoff_basic` at minimum; full `pio run` before merge.
- Bench: a real strip on an ESP32 board and on an ESP8266 (GPIO3), each
  effect selected from QLC+, switching, value 0, unassigned value, DMX
  silence blackout, button flip, config round-trip via the web UI.

## 9. Left to the builder

- Exact C++ shape of the plugin interface, registry, and parameter
  descriptors; how factories allocate effects.
- The runtime wrapper over NeoPixelBus method types (§5.4) and the NeoPixelBus
  version pin.
- Exact `info` key names (documented in the contract).
- How the ported effect code is restructured internally, as long as §6.3
  fidelity holds.
- Which concrete params each effect exposes beyond the ones named in §6.3.

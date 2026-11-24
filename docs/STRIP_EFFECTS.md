# STRIP Effects

A **STRIP** device drives an addressable LED strip (WS2812 / WS2812B / SK6812-RGB class, single data wire) with built-in light effects. You pick the effect from your lighting console with **one DMX channel**; the effect's settings are configured in the web UI, not in the console.

## Configuring a STRIP device

Add a device in the web UI, set **Type = STRIP**, then fill in:

| Setting | Config key | Default | Notes |
|---|---|---|---|
| Channel | `channel` | - | The one DMX channel that selects the effect. |
| LED count | `length` | `60` | 1-300. |
| Colour order | `colorOrder` | `GRB` | One of `RGB`, `RBG`, `GRB`, `GBR`, `BRG`, `BGR`. Try `GRB` first (most WS2812 strips); if red and green look swapped, change it. |
| Output pin | `pin` | `3` on ESP8266 | See [Wiring](#wiring). |
| Blackout | `blackout` | `true` | After 5 s without DMX the strip goes dark. |
| Effect settings | `effects` | defaults | Per-effect overrides, see [Effects](#effects). |

Changes take effect after a reboot (the web UI shows the reboot banner).

## DMX values

The DMX value on the strip's channel selects what runs. These numbers are **permanent**: they never change and are never reused, so a QLC+ show keeps working across firmware updates.

| DMX value | Result |
|---|---|
| `0` | Strip off (all LEDs black). |
| `1` | Fire |
| `2` | Spark |
| `3` | Wonder |
| any other value | Strip off. A mistyped value shows up as a dark strip. |

- Switching to a different effect is instant and the new effect starts from its beginning.
- Sending the same value again does not restart the effect.
- The button's short press turns the strip off and back on. "On" resumes the last selected effect; if none was ever selected, it starts the first effect (Fire).

## Effects

Settings are shown in the web UI under the effect's section. The JSON key is in brackets; the range and default are the defaults used when nothing is overridden. Out-of-range values are clamped.

### 1 - Fire

Hot-coal flickering flames. Flames of varying width appear along the strip, heat up and cool down, and die away. Runs continuously.

| Setting | Key | Range | Default |
|---|---|---|---|
| Flame chance | `sparking` | 0-255 | 40 |
| Max flames | `flames` | 1-60 | 60 |
| Min flame width | `minWidth` | 1-50 | 4 |
| Max flame width | `maxWidth` | 1-50 | 10 |
| Min heat | `minHeat` | 0-255 | 20 |
| Max heat | `maxHeat` | 0-255 | 150 |

### 2 - Spark

A dim grey background with random white twinkles that flare up and fade out. Runs continuously.

| Setting | Key | Range | Default |
|---|---|---|---|
| Spark chance | `sparking` | 0-255 | 240 |
| Max sparks | `count` | 1-60 | 30 |
| Fade length (frames) | `fadeFrames` | 1-32 | 4 |
| Background brightness | `minBrightness` | 0-255 | 2 |
| Spark brightness | `maxBrightness` | 0-255 | 255 |

### 3 - Wonder

A scripted show of about 12 seconds that plays **once**: coloured chases run along the strip, the background fades to green, then blue, then red (with brightness pulses), then yellow, then fades to a dim white. After that the strip **holds a white sparkle forever**. It does not loop back to the start.

| Setting | Key | Range | Default |
|---|---|---|---|
| Chase lights | `chases` | 1-5 | 5 |
| Chase speed (LEDs/frame) | `chaseSpeed` | 1-20 | 3 |
| Max sparks | `sparks` | 1-60 | 40 |
| Spark chance | `sparking` | 0-255 | 240 |

The step sequence itself is fixed; only the settings above are adjustable.

### Setting keys in the config

Effect overrides are stored per device under `effects`, keyed by effect id (`fire`, `spark`, `wonder`). Only values that differ from the default need to be set:

```json
{ "type": "STRIP", "channel": 10, "pin": 3, "length": 60, "colorOrder": "GRB",
  "effects": { "fire": { "sparking": 60 }, "wonder": { "chases": 3 } } }
```

## Wiring

- **Power:** WS2812 strips run at 5 V. Feed the strip's data line from the board's 3.3 V output through a level shifter if the strip is unreliable; many strips work without one, but a 5 V-tolerant shifter is the safe choice. Share ground between the board and the strip.
- **Long strips:** a strip draws roughly 60 mA per LED at full white. Inject 5 V power at the strip's start (and every 60-100 LEDs on long runs) instead of drawing everything through the board. Do not power a long strip from the board's USB or 3.3 V pin.
- **Data wire:** keep it short, or use a series resistor (about 330 ohm) near the strip's data input.

### ESP8266 pins

On ESP8266 only three pins can drive a strip reliably. Any other pin is rejected.

| Pin | Notes |
|---|---|
| `3` (RX, **default**) | Uses DMA. Disables serial receive (RX), so you cannot send serial commands while a strip runs on it. |
| `2` (TX1) | Cannot be used if a REPEATER device is configured (the DMX output uses it). On `d1_mini`, `nodemcuv2` and `heltec_wifi_kit_8` GPIO2 is the status LED: move the status LED to another pin in the config (`hw.ledPin`) first. |
| `1` (TX) | Shares UART0 TX with the serial log. The firmware keeps writing log output to Serial, so log text can corrupt the pixel data or make the strip glitch. Use only if you can live without logging. |

Rules that apply to every chip:

- The strip pin cannot equal the status LED pin, the button pin, or another device's pin.
- A strip that breaks a rule is **turned off** (not run) when the config is loaded. Check the device list in the web UI after changing pins.
- Max strips: **ESP8266 1**, **ESP32 8**, **ESP32-S2 / S3 4**.
- ESP32 family: only output-capable pins that are not tied to flash/PSRAM are accepted. Classic ESP32: 0-5, 12-19, 21-23, 25-27, 32-33. ESP32-S2: 0-21, 33-45. ESP32-S3: 0-21, 38-48. Other pins (input-only, flash/PSRAM, nonexistent) are rejected.

### ESP32-S3 DevKitC-1

The board's on-board RGB LED is not driven by the Arduino core in this firmware (it would conflict with the strip driver). Use an external strip on any free GPIO.

## Migrating from the old firmware

Older firmware used the Wonder cue with DMX values `1-99` (and `100 + N` to jump to a step). In this version:

- Reprogram the Wonder cue to DMX value **`3`**.
- The "jump to step" values (`100 + N`) are gone; Wonder always starts from the beginning.

## Adding an effect plugin

For firmware developers. The full checklist is in `AGENTS.md` section 6.

1. Add a header in `src/core/strip/` with the effect class and its `ParamDesc` table (copy the style of `fireEffect.h`).
2. Pick the **next free DMX value** (after the highest one used). Never renumber or reuse a value.
3. Add one line to `kEffects` in `src/core/strip/effectRegistry.h`, in ascending DMX order.
4. Extend the golden test in `test/test_stripeffects` so it pins the new value and id.
5. Update this file: DMX value table, effect section, and parameters.

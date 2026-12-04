# DMX Effects

A **DMX_EFFECT** device runs a built-in effect on the node's **physical DMX512 output**: the same DMX line, port and buffer a REPEATER uses. You pick the effect from your lighting console with **one DMX input channel**, and the effect drives whichever output channels its settings name. The settings are configured in the web UI, not in the console.

It works like a [STRIP](STRIP_EFFECTS.md), except the output is DMX fixtures instead of LEDs.

## Configuring a DMX_EFFECT device

Add a device in the web UI, set **Type = DMX_EFFECT**, then fill in:

| Setting | Config key | Default | Notes |
|---|---|---|---|
| Input channel | `channel` | - | The Art-Net channel whose value selects the effect. Independent of any STRIP's channel. |
| Blackout | `blackout` | `true` | After 5 s without Art-Net the effect stops and its output channels go to 0. |
| Effect settings | `effects` | defaults | Per-effect overrides, including which output channels each effect drives. See [Effects](#effects). |

Changes take effect after a reboot (the web UI shows the reboot banner).

### Rules

- **Not alongside a REPEATER.** A REPEATER forwards whole Art-Net frames onto the DMX line, so it owns the output. If a REPEATER is configured, every DMX_EFFECT device is disabled at load and shows as DISABLED. The web UI warns about this before you save.
- **Several DMX_EFFECT devices can share the line.** Each listens on its own input channel and writes only its own effect's output channels. If two effects write the same output channel, the last write wins.
- **Boards:** every board with a DMX port (ESP32 family and ESP8266, but not the Sonoffs).
- **ESP8266:** output channel 512 can't be driven (an ESPDMX library limit), and the DMX UART's TX pin is GPIO2, so a STRIP can't use GPIO2 on the same board.

## DMX values

The value on the input channel selects what runs. These numbers are **permanent**: they never change and are never reused, so a QLC+ show keeps working across firmware updates. They're numbered **independently** of strip effects: DMX effect `1` and strip effect `1` are unrelated.

| DMX value | Result |
|---|---|
| `0` | Off. The channels the last effect drove go to 0. |
| `1` | Blink |
| `2` | Embers |
| any other value | Off. A mistyped value shows up as nothing happening. |

Changing the value stops the running effect, zeroes the channels it drove, and starts the new one from its beginning. Sending the same value again doesn't restart it. The button's short press toggles the effect off and back on, resuming the last effect the console selected.

## Effects

### Blink (DMX value 1)

Toggles one output channel: on (at `level`) for the first half of each period, off (0) for the second. It also holds a second channel steady at `holdLevel` (by default channel 15 at 100%); set `holdChannel` to 0 to turn that off. It's mainly a test effect for checking the framework and the wiring.

| Setting | Key | Range | Default |
|---|---|---|---|
| Output DMX channel | `channel` | 1-512 | `14` |
| Period (ms) | `periodMs` | 20-60000 | `1000` |
| On level | `level` | 0-255 | `255` |
| Steady DMX channel (0 = none) | `holdChannel` | 0-512 | `15` |
| Steady level | `holdLevel` | 0-255 | `255` |

Config example, blinking channel 20 at 2 Hz:

```json
{ "type": "DMX_EFFECT", "channel": 1, "effects": { "blink": { "channel": 20, "periodMs": 500 } } }
```

### Embers (DMX value 2)

A glowing campfire charcoal on one RGB fixture with a dimmer channel (R, G, B, Brightness). The glow is a slow random walk. Each step moves the level only a little from where it is, by at most `variation`, and fades there smoothly over a random time between half of `changeMs` and `changeMs`. A gentle pull toward the middle of the range keeps it from sticking at the dark or bright end. The colour follows the heat like real coal, with a little random tint: brighter is yellower, dimmer is deeper red. Now and then a step is a **flare**: a slow swell of half to 1.5 times `variation` over 0.8-2 s, never two in a row, which the following steps let die down again.

The fixture's brightness channel is held at the `brightness` setting, and blue is held at 0. Any channel set to 0 isn't written, so a fixture without a dimmer or blue channel still works. Yellow tops out at green = 70% of red, because full green with full red looks greenish on most RGB fixtures.

| Setting | Key | Range | Default |
|---|---|---|---|
| Red DMX channel | `redChannel` | 0-512 | `16` |
| Green DMX channel | `greenChannel` | 0-512 | `17` |
| Blue DMX channel (0 = none) | `blueChannel` | 0-512 | `18` |
| Brightness DMX channel (0 = none) | `dimmerChannel` | 0-512 | `19` |
| Brightness | `brightness` | 0-255 | `255` |
| Darkest glow | `minLevel` | 0-255 | `60` |
| Brightest glow | `maxLevel` | 0-255 | `230` |
| Max change per step | `variation` | 1-255 | `30` |
| Slowest change (ms) | `changeMs` | 100-10000 | `2500` |
| Flare chance | `flareChance` | 0-255 | `25` |

For a calmer glow, lower `variation` or raise `changeMs`. For a livelier, windier fire, do the opposite. `flareChance` is out of 256 per step: `0` turns flares off, and `25` makes about one step in ten a flare.

Config example, a fixture at DMX address 1:

```json
{ "type": "DMX_EFFECT", "channel": 2, "effects": { "embers": { "redChannel": 1, "greenChannel": 2, "blueChannel": 3, "dimmerChannel": 4, "brightness": 200 } } }
```

## Timing

Effects are time-based. The device renders about every 20 ms, and the DMX line refreshes at 25 frames per second (every 40 ms), shared by all DMX_EFFECT devices. Timing therefore has about 40 ms of resolution on the line.

## Adding an effect (for developers)

Effects are plugins in `src/core/dmxfx/`: platform-free, with no Arduino code and no `millis()`, and natively tested.

1. Add a header with the effect class and a `ParamDesc` table (copy `blinkEffect.h`). `render(elapsedMs, out, rng)` writes only the channels the effect owns, through `out.set(channel, value)`; take randomness from `rng`, the controller's seeded generator, never `rand()`. The controller remembers every channel written and zeroes them when the effect stops.
2. Pick the **next free DMX value**, after the highest one in `effectRegistry.h`. Never renumber or reuse a value.
3. Add one line to `kEffects` in `src/core/dmxfx/effectRegistry.h`, in ascending value order.
4. Extend `test/test_dmxfx` to pin the new value and id and to test its output.
5. Update the DMX value table and effect section above.

No device, factory or web UI changes are needed: the web UI builds the settings form from `info.dmx_effects`.

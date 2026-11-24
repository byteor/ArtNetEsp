# LED Strip Device with Effect Plugins — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a `STRIP` device type that drives a WS2812-class LED strip and runs one of a set of registered effect plugins (Fire, Spark, Wonder), selected by a permanent DMX value on a single channel.

**Architecture:** All effect logic, the plugin registry, the DMX-value→effect state machine, colour helpers and strip-pin validation live header-only in `src/core/strip/` (Arduino-free, natively tested, like `core::DimmerLogic`). `src/device/strip.{h,cpp}` (`LedStrip : Device`) is a thin shell that pushes rendered frames through a runtime-selected NeoPixelBus output wrapper. Config/REST/web UI changes are additive; the web UI renders effect settings from a discovery list the firmware publishes in `info`.

**Tech Stack:** PlatformIO, Arduino (ESP8266 core / pioarduino ESP32), NeoPixelBus (only LED library — no FastLED), ArduinoJson 7, Unity (native tests), Vite + Preact + TS (web UI).

**Spec:** `docs/superpowers/specs/2026-11-24-led-strip-effects-design.md` — read it first; this plan argues from it.

**Port source (read-only):** `/Users/andvas/Projects/tinker/ArtNetEsp/src/strip/{Effect,Fire,Spark,Wonder}.{h,cpp}` and `src/device/strip.h`.

## Global Constraints

- Read `AGENTS.md` before starting. Gotchas #1, #4, #12, #13 and the §7 contract rule all apply.
- `src/core/**` stays Arduino-free and **header-only** (`[env:native]` compiles no `src/*.cpp`). No `Arduino.h`, `String`, `millis()`, `random()` — time and RNG are passed in.
- Exactly one DMX channel per strip. `channelCount()` returns `1`.
- Permanent DMX values: `fire = 1`, `spark = 2`, `wonder = 3`. Never renumber, never reuse.
- DMX value `0` and every unassigned value → strip off (black).
- Strip length range `1..300` (`MAX_STRIP_LEDS = 300`), default `60`. Colour order one of `RGB RBG GRB GBR BRG BGR`, default `GRB`, unknown → `GRB`.
- Frame interval: fixed `FRAME_INTERVAL_MS = 54` (not configurable).
- ESP8266 allowed strip pins: `3` (DMA, default), `2` (UART1), `1` (UART0). Max strips: ESP8266 `1`, ESP32 `8`, ESP32-S2 `4`, ESP32-S3 `4`.
- Strip pin may not equal `hw.ledPin`, `hw.buttonPin`, or any other enabled device's `pin`; on ESP8266 a GPIO2 strip is rejected if a `REPEATER` is configured. Rejected strips become `DISABLED` (existing invalid-pin pattern), first-come wins.
- `FEATURE_STRIP` is `0` on `BOARD_SONOFF_BASIC`/`BOARD_SONOFF_S31`, `1` elsewhere; test with `#if FEATURE_STRIP`.
- REST/config changes are additive only. Contract `docs/API_UX_DESIGN.md` goes `2.0.0 → 2.1.0` with one `Compatible` changelog entry that later tasks extend.
- Never stage `include/Version.h`, `version`, or `.vscode/*` (auto-generated, currently dirty). Always `git add` explicit paths.
- New/changed C++ must pass `clang-format --dry-run --Werror` (repo `.clang-format`) and the CI cppcheck invocation in `.github/workflows/ci.yml`.

## Review Focus

1. **Out-of-range/odd effect params** (e.g. Fire `minWidth > maxWidth`, `numSparks > length`, a stored value for an unknown effect id or key) → values clamped to descriptor range, unknown ignored, no crash/UB. *Pinned in Task 3 (`test_resolve_params_*`) and Task 4 (`test_fire_min_width_above_max_width`).*
2. **Very short or max-length strips** (`length = 1`, `length = 300`) with default params → every effect renders 500 frames with no out-of-bounds write. *Pinned in Tasks 3/4/5 (`test_<effect>_extreme_lengths`) — the native env adds `-fsanitize=address,undefined` in Task 2.*
3. **QLC+ fading the channel through values** (rapid 0→1→2→3→7→3 changes every frame) → final state matches the last value; no stale effect keeps rendering. *Pinned in Task 6 (`test_rapid_value_changes_end_on_last`).*
4. **Boot with no Art-Net yet** → strip is black, not garbage, until a value arrives. *Pinned in Task 6 (`test_initial_state_is_off_and_black`) and Task 8 (`start()` pushes a black frame).*
5. **Conflicting strip configs** (two strips on ESP8266, strip on `hw.ledPin`, GPIO2 + REPEATER, S3 with 5 strips) → deterministic rejection of the later entry only. *Pinned in Task 7 (`test_validate_strips_*`).*

---

## File Structure

| File | Responsibility |
|---|---|
| `src/core/strip/color.h` | `Rgb`, `Rng` (seedable xorshift), `heatColor()`, `dim()`, `blend()`, named colours, `ColorOrder` + wire strings + `applyOrder()`, strip constants |
| `src/core/strip/effect.h` | `Effect` interface, `ParamDesc`, `EffectInfo`, `StripParam`, `resolveParams()` |
| `src/core/strip/sparkEffect.h` / `fireEffect.h` / `wonderEffect.h` | The three ported plugins |
| `src/core/strip/effectRegistry.h` | The one static table of plugins + lookups (the only file touched to add an effect) |
| `src/core/strip/stripController.h` | DMX value → active effect state machine, flip, frame rendering |
| `src/core/strip/stripPins.h` | `StripChip`, allowed pins, max strips, `validateStrips()` |
| `src/device/stripOutput.{h,cpp}` | Runtime wrapper over concrete `NeoPixelBus<…>` types |
| `src/device/strip.{h,cpp}` | `LedStrip : Device` shell |
| `test/test_stripcore/`, `test_stripeffects/`, `test_stripcontroller/`, `test_strippins/` | Native suites |
| `web/src/components/StripEffects.tsx` | Effect settings rendered from `info.strip_effects` |
| `docs/STRIP_EFFECTS.md` | User-facing effects README |

---

### Task 1: De-risk NeoPixelBus on every platform + `FEATURE_STRIP`

The ESP32 envs use pioarduino (Arduino-ESP32 3.x / IDF 5). NeoPixelBus's RMT driver may collide with IDF 5's new RMT driver ("CONFLICT! driver_ng is not allowed to be used with the legacy driver" abort at boot). Prove it works before writing anything else.

**Files:**
- Modify: `src/boards/features.h` (add `FEATURE_STRIP`)
- Modify: `platformio.ini` (add NeoPixelBus to every non-sonoff env's `lib_deps`; for sonoff, add `NeoPixelBus` to `lib_ignore`)
- Create (temporary, deleted at end of task): `src/device/stripSpike.cpp`

**Interfaces:**
- Produces: `FEATURE_STRIP` (always-defined 0/1); `makuna/NeoPixelBus` pinned to the exact version that passed this task.

- [ ] **Step 1:** Add `FEATURE_STRIP` to `features.h` mirroring `FEATURE_DIMMER` (0 on the two sonoff boards, 1 elsewhere). Add `makuna/NeoPixelBus@^2.8` to non-sonoff `lib_deps`.
- [ ] **Step 2:** In `stripSpike.cpp` (`#if FEATURE_STRIP`), a free function `void stripSpike()` that constructs, `Begin()`s, sets 8 pixels and `Show()`s: on ESP8266 one bus each of `NeoEsp8266Dma800KbpsMethod`, `NeoEsp8266Uart1800KbpsMethod`, `NeoEsp8266Uart0800KbpsMethod` (feature `NeoRgbFeature`); on ESP32 `NeoPixelBus<NeoRgbFeature, NeoEsp32RmtNWs2812xMethod>(8, pin, NeoBusChannel_0)` with a runtime `pin`. Call it from `App::setup()` temporarily.
- [ ] **Step 3:** Run `pio run -e d1_mini_oled -e esp32-devkitc-v4 -e lolin_s2_mini -e esp32-s3-devkitc-1 -e sonoff_basic`. Expected: all SUCCESS.
- [ ] **Step 4 (bench, needs the user's board):** flash `seeed_xiao_esp32s3` (bench board), open the monitor. Expected: normal boot log, no `driver_ng` CONFLICT abort, web UI reachable. **If it aborts:** try NeoPixelBus's newest 2.8.x/2.9.x release; if still broken, STOP and report to the user with the error — do not switch libraries unilaterally.
- [ ] **Step 5:** Pin the exact working version (`makuna/NeoPixelBus@2.x.y`), delete `stripSpike.cpp` and the `App::setup()` call, rebuild the 5 envs from Step 3.
- [ ] **Step 6: Commit** — `git add src/boards/features.h platformio.ini` — `build: add NeoPixelBus and FEATURE_STRIP`. Also update `AGENTS.md` Gotcha #4 (now five `FEATURE_*` flags) in this commit.

---

### Task 2: `core/strip/color.h` — colour primitives, RNG, colour order

**Files:**
- Create: `src/core/strip/color.h`
- Create: `test/test_stripcore/test_stripcore.cpp`
- Modify: `platformio.ini` `[env:native]`: `build_flags = -std=gnu++17 -fsanitize=address,undefined -fno-omit-frame-pointer` and `build_unflags`/link flags as needed so sanitizers link (`-fsanitize=...` must reach the linker too, e.g. via `extra_scripts` or `LINKFLAGS`; verify the existing suites still pass).

**Interfaces (namespace `core::strip`):**
- Produces:
  - `struct Rgb { uint8_t r, g, b; }` with `operator==`.
  - `constexpr uint16_t MAX_STRIP_LEDS = 300; constexpr uint16_t DEFAULT_STRIP_LENGTH = 60; constexpr uint32_t FRAME_INTERVAL_MS = 54;`
  - `class Rng { explicit Rng(uint32_t seed); uint8_t random8(); uint8_t random8(uint8_t lim); uint8_t random8(uint8_t min, uint8_t lim); uint16_t random16(); uint16_t random16(uint16_t lim); }` — xorshift32 (seed 0 → 1). Ranged forms use FastLED semantics: `random8(lim) = (random8()*lim)>>8`, `random8(min,lim) = min + random8(lim-min)` (if `lim <= min` return `min`), `random16(lim) = (random16()*lim)>>16`.
  - `Rgb heatColor(uint8_t temperature)` — FastLED's `HeatColor` exactly: `t192 = scale8_video(temp,191)` where `scale8_video(i,s) = ((i*s)>>8) + ((i&&s)?1:0)`; `ramp = (t192 & 0x3F) << 2`; `t192 & 0x80 → {255,255,ramp}`, `& 0x40 → {255,ramp,0}`, else `{ramp,0,0}`.
  - `Rgb dim(Rgb c, uint8_t ratio)` — NeoPixelBus `Dim`: each channel `(v * (ratio + 1)) >> 8`.
  - `Rgb blend(Rgb a, Rgb b, float progress)` — NeoPixelBus `LinearBlend`: `a + (b - a) * progress` per channel, as `uint8_t`.
  - `Rgb grey(uint8_t v)` → `{v,v,v}` (replaces old single-arg `RgbColor(v)`).
  - Named colours (FastLED values): `BLACK {0,0,0}`, `LAWN_GREEN {0x7C,0xFC,0x00}`, `BLUE {0,0,255}`, `RED {255,0,0}`, `YELLOW {255,255,0}`, `WHITE {255,255,255}`.
  - `enum class ColorOrder : uint8_t { RGB, RBG, GRB, GBR, BRG, BGR };` `const char *toWireString(ColorOrder)`, `ColorOrder colorOrderFromWire(const char *)` (unknown/null → `GRB`), `void applyOrder(ColorOrder, Rgb c, uint8_t out[3])` — `out` is the byte sequence sent on the wire (e.g. GRB → `{g,r,b}`).

- [ ] **Step 1: Write the failing tests** in `test_stripcore.cpp` (structure like `test/test_dimmerlogic`):
  - `test_heat_color_matches_fastled`: `heatColor(0) == {0,0,0}`, `heatColor(85) == {255,0,0}`, `heatColor(150) == {255,192,0}`, `heatColor(255) == {255,255,252}` (hand-computed from the formula below).
  - `test_dim_matches_neopixelbus`: `dim({255,128,0},255) == {255,128,0}`, `dim({255,128,0},127) == {127,64,0}`, `dim({200,200,200},0) == {0,0,0}`.
  - `test_blend_endpoints_and_midpoint`: `blend(BLACK,WHITE,0) == BLACK`, `(…,1.0f) == WHITE`, `(…,0.5f) == {127,127,127}`.
  - `test_color_order_round_trip`: for all six, `colorOrderFromWire(toWireString(o)) == o`; `colorOrderFromWire("xyz") == GRB`; `colorOrderFromWire(nullptr) == GRB`.
  - `test_apply_order_permutes_bytes`: `{1,2,3}` → RGB `{1,2,3}`, GRB `{2,1,3}`, BGR `{3,2,1}`, BRG `{3,1,2}`, RBG `{1,3,2}`, GBR `{2,3,1}`.
  - `test_rng_deterministic_and_bounded`: two `Rng(42)` produce identical 1000-value `random8()` sequences; `random8(10)` always `< 10`; `random8(4,10)` in `[4,10)`; `random8(10,4) == 10`; `random16(300)` always `< 300`; `Rng(0)` does not return all zeros.
- [ ] **Step 2:** `pio test -e native -f test_stripcore` → FAIL (header missing).
- [ ] **Step 3:** Implement `color.h` per Interfaces. (Verify the `heatColor` expectations against the formula while implementing; if an expected value in Step 1 disagrees with the exact FastLED formula, the formula wins — fix the test and note it in the commit.)
- [ ] **Step 4:** `pio test -e native` → all suites PASS (including existing ones under the sanitizers).
- [ ] **Step 5: Commit** — `feat(core): strip colour helpers, RNG and colour order`.

---

### Task 3: Plugin interface, registry, param resolution + Spark plugin

**Files:**
- Create: `src/core/strip/effect.h`, `src/core/strip/sparkEffect.h`, `src/core/strip/effectRegistry.h`
- Create: `test/test_stripeffects/test_stripeffects.cpp`

**Interfaces (namespace `core::strip`):**
- Consumes: Task 2 (`Rgb`, `Rng`, `grey`, constants).
- Produces:
  - `constexpr uint8_t MAX_EFFECT_PARAMS = 8;`
  - `struct ParamDesc { const char *key; const char *label; int32_t min, max, def; };` (all params are integers)
  - `struct StripParam { std::string effect; std::string key; int32_t value; };` — one stored override.
  - `class Effect { public: virtual ~Effect() = default; virtual void render(Rgb *frame, uint16_t length, Rng &rng) = 0; };` — called once per frame; must write all `length` pixels.
  - `using EffectFactory = std::unique_ptr<Effect> (*)(uint16_t length, const int32_t *params);`
  - `struct EffectInfo { uint8_t dmxValue; const char *id; const char *name; const ParamDesc *params; uint8_t paramCount; EffectFactory create; };`
  - `void resolveParams(const EffectInfo &e, const std::vector<StripParam> &stored, int32_t out[MAX_EFFECT_PARAMS])` — `out[i]` = stored value for (`e.id`, `params[i].key`) clamped to `[min,max]`, else `def`. Unknown effects/keys ignored.
  - `effectRegistry.h`: `const EffectInfo *effects(); size_t effectCount(); const EffectInfo *findEffectByDmxValue(uint8_t v); const EffectInfo *findEffectById(const char *id);` (nullptr if absent). Table entries in ascending `dmxValue`.
  - Spark params (key, label, min, max, def), in this order: `sparking` "Spark chance" 0–255 def 240; `count` "Max sparks" 1–60 def 30; `fadeFrames` "Fade length (frames)" 1–32 def 4; `minBrightness` "Background brightness" 0–255 def 2; `maxBrightness` "Spark brightness" 0–255 def 255.

- [ ] **Step 1: Write the failing tests:**
  - `test_registry_dmx_values_are_permanent` (golden): `findEffectByDmxValue(1)->id == "fire"`, `(2) == "spark"`, `(3) == "wonder"`; `findEffectByDmxValue(0) == nullptr`; `findEffectByDmxValue(4) == nullptr` *(update this line, never the others, when effect 4 is added)*. In this task assert only `spark == 2` plus the two nullptr lines; Tasks 4 and 5 add the `fire == 1` / `wonder == 3` lines.
  - `test_registry_values_and_ids_unique`: no two entries share `dmxValue` or `id`; no `dmxValue == 0`; every `paramCount <= MAX_EFFECT_PARAMS`; every `def` within `[min,max]`.
  - `test_resolve_params_defaults_clamp_and_ignore`: with stored `{spark,sparking,999}`, `{spark,bogus,5}`, `{nosuch,count,5}`, `{spark,count,-3}` → `sparking == 255`, `count == 1`, others default.
  - `test_spark_background_and_peak`: `Rng(1)`, length 50, defaults, `sparking` override 0 → after 10 renders every pixel `== grey(2)`. With `sparking` 255, after one render at least one pixel `== grey(255)` *(port semantics: new spark gets `progress = fadeFrames + 1`, then decrements and draws `min + progress*(max-min)/fadeFrames` on the next frame — check the frame index this lands on and assert accordingly)*.
  - `test_spark_extreme_lengths`: lengths 1 and 300, defaults, 500 renders, no sanitizer error.
- [ ] **Step 2:** `pio test -e native -f test_stripeffects` → FAIL.
- [ ] **Step 3:** Implement `effect.h`, `effectRegistry.h` (registry includes each effect header; table is an `inline const EffectInfo kEffects[]`), and `sparkEffect.h` porting `Spark.cpp` (`keepAlive` order: fill background, process sparks, maybe ignite). Spark slots are a `std::vector` sized by `count`.
- [ ] **Step 4:** `pio test -e native` → PASS.
- [ ] **Step 5: Commit** — `feat(core): strip effect plugin registry + Spark effect`.

---

### Task 4: Fire plugin

**Files:**
- Create: `src/core/strip/fireEffect.h`
- Modify: `src/core/strip/effectRegistry.h` (entry `{1, "fire", "Fire", …}`)
- Test: `test/test_stripeffects/test_stripeffects.cpp`

**Interfaces:**
- Consumes: Task 3 interface; `heatColor`.
- Fire params, in order: `sparking` "Flame chance" 0–255 def 40; `flames` "Max flames" 1–60 def 60; `minWidth` "Min flame width" 1–50 def 4; `maxWidth` "Max flame width" 1–50 def 10; `minHeat` "Min heat" 0–255 def 20; `maxHeat` "Max heat" 0–255 def 150. Animation length fixed at 128 (precomputed `sin` table, as `Fire::init`). Default heat = `minHeat + (maxHeat - minHeat) / 2`.

- [ ] **Step 1: Write the failing tests:**
  - Extend `test_registry_dmx_values_are_permanent` with the `fire == 1` assertion.
  - `test_fire_idle_is_uniform_default_heat`: defaults with `sparking` 0, length 30 → every pixel `== heatColor(85)` after 5 renders.
  - `test_fire_flames_vary_heat`: defaults, `Rng(7)`, length 100, 200 renders → at least one frame contains a pixel `!= heatColor(85)`.
  - `test_fire_min_width_above_max_width`: `minWidth` 20, `maxWidth` 5 → 200 renders, no crash/sanitizer error (implementation swaps them).
  - `test_fire_extreme_lengths`: lengths 1 and 300, defaults, 500 renders.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Port `Fire.cpp` (`newFlame`, `setHeatValue`, `processFlames`, `keepAlive`) faithfully; heat buffer and flames are `std::vector`s sized `length`/`flames`; replace FastLED calls with `Rng`/`heatColor`; clamp heat writes to `0..255`.
- [ ] **Step 4:** `pio test -e native` → PASS.
- [ ] **Step 5: Commit** — `feat(core): Fire strip effect`.

---

### Task 5: Wonder plugin

**Files:**
- Create: `src/core/strip/wonderEffect.h`
- Modify: `src/core/strip/effectRegistry.h` (entry `{3, "wonder", "Wonder", …}`)
- Test: `test/test_stripeffects/test_stripeffects.cpp`

**Interfaces:**
- Consumes: Task 3 interface; `dim`, `blend`, `grey`, named colours.
- Produces (for tests): `int WonderEffect::currentStep() const`.
- Wonder params, in order: `chases` "Chase lights" 1–5 def 5; `chaseSpeed` "Chase speed (LEDs/frame)" 1–20 def 3; `sparks` "Max sparks" 1–60 def 40; `sparking` "Spark chance" 0–255 def 240. (`chaseWidth` was unused in the old render path — not exposed.)
- Fixed: 11 steps exactly as `Wonder::setUpElka()` (step table incl. the commented-out entries staying out), 20 frames per step, chase colours `{200,0,0} {0,200,0} {0,0,200} {0,100,150} {150,0,200}` (the out-of-bounds 6th and the random loop are dropped), spark fade 4 frames, spark min brightness 2, initial brightness 255. After step 10 completes, stay on step 10 forever.

- [ ] **Step 1: Write the failing tests:**
  - Extend the golden registry test with `wonder == 3`.
  - `test_wonder_starts_at_step_zero`: fresh effect → `currentStep() == 0`.
  - `test_wonder_advances_every_20_frames`: after 20 renders `currentStep() == 1`; after 200 renders `== 10`.
  - `test_wonder_holds_last_step`: after 2000 renders `currentStep() == 10`, and with `sparking` 0 every pixel equals the step-10 background (step 9's end colour, i.e. `WHITE` dimmed to brightness 7 → `dim(WHITE,7)`) — verify the exact value against the port and pin it.
  - `test_wonder_fades_in_green`: during step 2 (renders 41–60) the background moves from `BLACK` toward `LAWN_GREEN` (pixel G channel at render 60 > at render 41) — sample a pixel no chase is on (choose index after checking chase positions, or set `chases` 1).
  - `test_wonder_extreme_lengths`: lengths 1 and 300, 500 renders.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Port `Wonder.cpp` (`setUpElka`, `processLights` = brightness → background → chase → sparks, `processSteps`, `setStep`, `keepAlive` fill = `dim(bgColor, brightness)`). Guard `chaseGap()` against `length < chases` (gap ≥ 1).
- [ ] **Step 4:** `pio test -e native` → PASS.
- [ ] **Step 5: Commit** — `feat(core): Wonder strip effect (11-step routine, holds sparkle)`.

---

### Task 6: `StripController` — DMX value → effect state machine

**Files:**
- Create: `src/core/strip/stripController.h`
- Create: `test/test_stripcontroller/test_stripcontroller.cpp`

**Interfaces (namespace `core::strip`):**
- Consumes: registry + `resolveParams` (Task 3), `Rng`.
- Produces:
  - `StripController(uint16_t length, std::vector<StripParam> params, uint32_t seed)` — length clamped to `1..MAX_STRIP_LEDS`.
  - `void setValue(uint8_t v)` — same value as current: no-op. Otherwise: assigned value → destroy current effect, create the new one fresh (`resolveParams` + `create`); `0`/unassigned → destroy, off.
  - `uint8_t value() const` — last value set (what `Device::get()` returns).
  - `void flip()` — on → off (remembers the running value); off → recreate last running value, or the lowest-`dmxValue` registered effect if none ever ran. `value()` reflects the new state.
  - `bool isOn() const`; `const EffectInfo *active() const`.
  - `void render(Rgb *frame)` — on: delegates to the effect; off: fills `length()` pixels with `BLACK`.
  - `uint16_t length() const`.

- [ ] **Step 1: Write the failing tests:**
  - `test_initial_state_is_off_and_black`: fresh controller → `!isOn()`, `value() == 0`, render gives all `BLACK`.
  - `test_assigned_value_selects_effect`: `setValue(2)` → `active()->id == "spark"`, `isOn()`.
  - `test_unassigned_value_blanks`: `setValue(2); setValue(77)` → `!isOn()`, `value() == 77`, render all `BLACK`.
  - `test_same_value_does_not_restart`: `setValue(3)`, render 30 frames, `setValue(3)` → Wonder still past step 0 (expose via a second controller comparison or `active()` pointer identity — pin whichever the implementation offers; simplest: controller exposes `const Effect *effect() const` and the pointer is unchanged).
  - `test_switch_restarts_effect`: `setValue(3)`, 30 renders, `setValue(1)`, `setValue(3)` → new Wonder instance (pointer changed).
  - `test_rapid_value_changes_end_on_last`: sequence `0,1,2,3,7,3` with one render between each → `active()->id == "wonder"`.
  - `test_flip_off_and_resume`: `setValue(1); flip()` → off, `value() == 0`; `flip()` → `active()->id == "fire"`, `value() == 1`.
  - `test_flip_with_no_history_picks_lowest`: fresh → `flip()` → `active()->dmxValue == 1`.
  - `test_length_clamped`: `StripController(0, {}, 1).length() == 1`; `(1000, …) == 300`.
- [ ] **Step 2:** Run → FAIL. **Step 3:** Implement. **Step 4:** `pio test -e native` → PASS.
- [ ] **Step 5: Commit** — `feat(core): StripController DMX state machine`.

---

### Task 7: Config schema, codec, strip validation (+ contract doc)

**Files:**
- Modify: `src/core/dmxTypes.h` (`Strip = 5`, wire `"STRIP"`)
- Modify: `src/core/configModel.h` (`DeviceConfig` gains `uint16_t length = 60; core::strip::ColorOrder colorOrder = GRB; std::vector<core::strip::StripParam> effects;`)
- Modify: `src/core/configCodec.h`
- Create: `src/core/strip/stripPins.h`
- Modify: `src/config.cpp` (`configFromJson` dmx loop + post-hw validation)
- Modify: `docs/API_UX_DESIGN.md` (§6.3, §6.4, header version `2.1.0`, new changelog entry)
- Test: `test/test_dmxtypes/`, `test/test_configcodec/`, create `test/test_strippins/test_strippins.cpp`

**Interfaces:**
- Consumes: `ColorOrder`, `StripParam`, `MAX_STRIP_LEDS` (Task 2/3).
- Produces:
  - Codec: `dmxChannelFromJson` reads `length` (default `defaults.length`, clamped `1..300`), `colorOrder` (string via `colorOrderFromWire`, missing → `defaults.colorOrder`), `effects` (object of objects; integer values only become `StripParam`s; non-integers skipped). `dmxChannelToJson` always writes `length` and `colorOrder`; writes `effects` as `{id:{key:value}}` only when non-empty.
  - `stripPins.h` (namespace `core::strip`): `enum class StripChip { Esp8266, Esp32, Esp32S2, Esp32S3 };` `bool isAllowedStripPin(uint8_t pin, StripChip chip)` (ESP8266: 1,2,3; ESP32 family: `core::isValidGpio(pin, true)`); `uint8_t maxStrips(StripChip)` (1/8/4/4); `const uint8_t *allowedStripPins(StripChip, size_t &count)` (ESP8266 → `{3,2,1}`, others → nullptr/0 = "any valid GPIO"); `size_t validateStrips(std::vector<DeviceConfig> &dmx, const HardwareConfig &hw, StripChip chip)` — walks in order, sets offending `Strip` entries to `Disabled`, returns the number rejected.
  - `config.cpp`: map build target to `StripChip` (`CONFIG_IDF_TARGET_ESP32S2` / `_ESP32S3` / `ESP32` / ESP8266); a `STRIP` entry whose JSON has no `pin` key gets pin `3` on ESP8266; skip the generic `isValidGpio` rejection for `Strip` (validateStrips owns it); call `validateStrips` after `hardware` is parsed and `LOG` each rejection count.

- [ ] **Step 1: Write the failing tests:**
  - `test_dmxtypes`: `"STRIP"` round-trips to `DmxType::Strip`.
  - `test_configcodec`: `test_strip_fields_round_trip` (`length 120`, `colorOrder "BGR"`, `effects {"fire":{"sparking":60}}` → identical JSON back); `test_strip_defaults_when_missing` (`length 60`, `GRB`, empty effects); `test_strip_length_clamped` (`0 → 1`, `5000 → 300`); `test_strip_effects_non_int_skipped` (`{"fire":{"sparking":"hot"}}` → no params); `test_full_esp8266_config_fits_buffer`: 4 devices (one STRIP with every Fire/Spark/Wonder param overridden, three DIMMERs) + a `hw` block with 31-char auth user/pass + 31-char host → `measureJson(doc) < 2048`.
  - `test_strippins`: `test_esp8266_allowed_pins` (1,2,3 yes; 4,5,0 no); `test_validate_strips_second_esp8266_strip_rejected`; `test_validate_strips_pin_equals_led_pin_rejected`; `test_validate_strips_pin_equals_button_pin_rejected`; `test_validate_strips_pin_clashes_with_other_device_rejected` (the strip, not the relay, is rejected); `test_validate_strips_gpio2_with_repeater_rejected_on_esp8266` (and allowed on ESP32); `test_validate_strips_s3_fifth_strip_rejected`; `test_validate_strips_non_strip_untouched`.
- [ ] **Step 2:** `pio test -e native` → new tests FAIL.
- [ ] **Step 3:** Implement codec, `stripPins.h`, `dmxTypes.h`/`configModel.h` changes, then the `config.cpp` wiring.
- [ ] **Step 4:** `pio test -e native` → PASS; `pio run -e d1_mini_oled -e esp32-devkitc-v4 -e sonoff_basic` → SUCCESS.
- [ ] **Step 5:** Update `docs/API_UX_DESIGN.md`: `STRIP` in §6.4; `length`, `colorOrder`, `effects` rows in §6.3 (used by STRIP; `pin` row now also STRIP); validation rules from Global Constraints; contract `2.1.0`, changelog `### 2.1.0 — <date> — Compatible` listing these additions.
- [ ] **Step 6: Commit** — `feat(config): STRIP device type schema + strip pin validation`.

---

### Task 8: `LedStrip` device + NeoPixelBus output + factory

**Files:**
- Create: `src/device/stripOutput.h`, `src/device/stripOutput.cpp`
- Create: `src/device/strip.h`, `src/device/strip.cpp`
- Modify: `src/app/deviceFactory.cpp`

**Interfaces:**
- Consumes: `StripController` (Task 6), `applyOrder` (Task 2), `DeviceConfig` strip fields (Task 7), `FEATURE_STRIP` (Task 1).
- Produces:
  - `class StripOutput { public: virtual ~StripOutput() = default; virtual void begin() = 0; virtual void setPixel(uint16_t i, const uint8_t bytes[3]) = 0; virtual bool canShow() = 0; virtual void show() = 0; };`
  - `std::unique_ptr<StripOutput> makeStripOutput(uint8_t pin, uint16_t length);` — ESP8266: pin 3/2/1 → DMA/UART1/UART0 method, other → nullptr. ESP32: RMT method, `NeoBusChannel` = a file-static counter incremented per call (strips are created once at boot); returns nullptr once channels are exhausted. All buses use `NeoRgbFeature` (colour order is applied in software).
  - `class LedStrip : public Device` — `LedStrip(uint8_t universe, const art::DeviceConfig &cfg)`; `start()` creates output, `begin()`, pushes one black frame (logs and stays inert if output is nullptr); `set(ch,v)` → `controller.setValue(v)` when `ch == channel`; `get` → `controller.value()`; `flip()` → `controller.flip(); manualOverride = true;`; `isEnabled()` → `controller.isOn()`; `channelCount()` → 1; `tick()` → every `FRAME_INTERVAL_MS` (`millis() - last >= 54`) and if `canShow()`: `controller.render(frame)`, `applyOrder` each pixel into `setPixel`, `show()`; then `Device::tick()`. Frame buffer `std::vector<core::strip::Rgb>` sized once. Controller seed from `micros()`.
  - Factory: `#if FEATURE_STRIP case art::DmxType::Strip: return std::make_unique<LedStrip>(universe, cfg);`

- [ ] **Step 1:** Implement the four files + factory case, wrapped in `#if FEATURE_STRIP`.
- [ ] **Step 2:** `pio run` (all 12 envs) → SUCCESS. Record flash/RAM delta for `d1_mini_oled` vs `main` in the commit message.
- [ ] **Step 3:** clang-format + the CI cppcheck command on `src/` → clean.
- [ ] **Step 4: Commit** — `feat(device): LedStrip device driving NeoPixelBus`.

---

### Task 9: REST discovery + web UI (+ contract doc)

**Files:**
- Modify: `src/net/webApi.cpp` (`fillInfo`)
- Modify: `web/src/types.ts`, `web/src/components/DeviceCard.tsx`
- Create: `web/src/components/StripEffects.tsx`
- Rebuild + commit: `data/www/*`
- Modify: `docs/API_UX_DESIGN.md` (§6.5, §7; extend the 2.1.0 entry)

**Interfaces:**
- Consumes: registry, `allowedStripPins`, `maxStrips` (Tasks 3, 7).
- Produces (all under `#if FEATURE_STRIP`, absent on sonoff):
  - `info.strip_effects`: `[{ "value": int, "id": str, "name": str, "params": [{ "key", "label", "min", "max", "default" }] }]` in registry order.
  - `info.strip_pins`: array of allowed GPIOs (ESP8266 `[3,2,1]`); omitted on ESP32 family (= any valid GPIO).
  - `info.max_strips`: int.
  - TS: `DmxType` gains `"STRIP"`; `DeviceConfig` gains optional `length?`, `colorOrder?`, `effects?: Record<string, Record<string, number>>`; `Info` gains optional `strip_effects?`, `strip_pins?`, `max_strips?`.

- [ ] **Step 1:** Add the three `info` keys in `fillInfo`. `pio run -e d1_mini_oled -e esp32-devkitc-v4 -e sonoff_basic` → SUCCESS.
- [ ] **Step 2:** UI: `"STRIP"` in `TYPES` only when `info.strip_effects` exists. STRIP card fields: channel, pin (`<select>` of `strip_pins` when present, number input otherwise; switching type to STRIP sets pin to `strip_pins[0]` if present), length (1–300), colour order (`<select>` of the six), blackout, then `<StripEffects>`: a collapsible group, one sub-section per effect headed `"<name> — DMX value <value>"`, a number input per param (min/max from descriptor, placeholder = default). Saving sends only params that differ from default; drop empty effect objects. Disable "add STRIP" (or show an inline error) when the config already has `max_strips` STRIP devices.
- [ ] **Step 3:** `cd web && npm run build` → success; `npm run typecheck`/`tsc --noEmit` if the project has it → clean.
- [ ] **Step 4:** Dev check against the bench: `DEVICE=http://<bench>.local npm run dev`, add a STRIP device, change a Fire param, save, reload → values persist; `GET /config` shows only the overridden param.
- [ ] **Step 5:** Update `API_UX_DESIGN.md` §6.5 (three `info` keys) and §7 (STRIP card + effects group, visibility rules); extend the 2.1.0 changelog entry.
- [ ] **Step 6: Commit** — `git add src/net/webApi.cpp web/src data/www docs/API_UX_DESIGN.md` — `feat(web): STRIP device card with discovered effect settings`.

---

### Task 10: User docs

**Files:**
- Create: `docs/STRIP_EFFECTS.md`
- Modify: `README.md` (device-type list, link, tick TODO "DMX: NeoPixel strip (new type)")
- Modify: `AGENTS.md` (§3 layout incl. `src/core/strip/` and the new tests, §6 device table row + "Adding a new strip effect" checklist, §4 flag table `FEATURE_STRIP`)

- [ ] **Step 1:** Write `STRIP_EFFECTS.md`: what a STRIP device is; strip config (length, pin, colour order); the permanent DMX value table (0 off, 1 Fire, 2 Spark, 3 Wonder, unassigned = off) with the never-renumber rule; one section per effect (what it looks like, every param with label/range/default — copied from the registry); wiring notes (ESP8266 pins 3/2/1, GPIO3 disables serial RX, GPIO1 takes over the serial log, GPIO2 is the status LED on d1_mini/nodemcuv2/heltec so move `hw.ledPin` first, GPIO2 can't coexist with a Repeater, max strips per chip, 5 V data level/power injection advice); migration note from the old firmware ("reprogram the Wonder cue to DMX value 3; jump-to-step values are gone"); "Adding an effect plugin" (new header in `src/core/strip/`, next free DMX value, one registry line, extend the golden test, update this file).
- [ ] **Step 2:** README + AGENTS.md edits.
- [ ] **Step 3: Commit** — `docs: STRIP effects README, README and AGENTS updates`.

---

### Task 11: Full verification + bench (needs the user's hardware)

- [ ] **Step 1:** `pio test -e native` → all PASS. `pio run` → 12/12 SUCCESS. clang-format + cppcheck → clean.
- [ ] **Step 2 (ESP32 bench):** flash firmware + FS to the bench board; configure a STRIP (real strip, pin per board); from QLC+ (or `tools/hil_smoke.py`-style Art-Net sender) send 1, 2, 3, 0, 77, 3→1 switch; confirm visuals, Wonder holds sparkle after ~12 s, 5 s silence blacks out, `blackout:false` keeps running, button toggles off/on.
- [ ] **Step 3 (ESP8266):** same checks on a d1_mini with the strip on GPIO3.
- [ ] **Step 4:** Report results to the user (pass/fail per check, flash/RAM numbers); do not merge or push without their go-ahead.

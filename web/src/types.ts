// Mirrors the firmware config schema (src/config.{h,cpp}, src/core/configModel.h,
// src/core/configCodec.h) and the GET /config / GET /status responses.

export type DmxType =
  | "BINARY"
  | "DIMMER"
  | "SERVO"
  | "REPEATER"
  | "STRIP"
  | "DMX_EFFECT"
  | "DISABLED";

export interface Info {
  id: string;
  chip: string;
  version: string;
  built: string;
  max_dmx_devices: number;
  ssid: string;
  rssi: number;
  uptime: number;
  free_heap: number;
  // GET /status also reports the pending-reboot flag (optional for older fw).
  _needReboot?: boolean;
  // True when ElegantOTA's /update endpoint is compiled in (false on sonoff
  // boards built with DISABLE_OTA). Optional for older fw that didn't report it.
  ota?: boolean;
  // LED-strip discovery (absent on builds without strip support).
  strip_effects?: StripEffectInfo[];
  // Allowed strip GPIOs (ESP8266); absent = any valid GPIO.
  strip_pins?: number[];
  max_strips?: number;
  // DMX_EFFECT discovery (absent on builds without a DMX port). Same shape as
  // strip_effects; values are numbered independently of strip effects.
  dmx_effects?: StripEffectInfo[];
  // Default DMX preset (GET/POST /preset): number of channels saved, and
  // whether it's driving the devices right now (no Art-Net). Optional for
  // older firmware without preset support.
  preset_channels?: number;
  preset_active?: boolean;
}

/** Default DMX preset: DMX channel ("1".."512") -> value (0..255). */
export type DmxPreset = Record<string, number>;

/** GET /dmx-input: the last Art-Net frame received (non-zero channels). */
export interface DmxInput {
  received: boolean;
  age_ms: number;
  values: DmxPreset;
}

export interface StripParamInfo {
  key: string;
  label: string;
  min: number;
  max: number;
  default: number;
}

export interface StripEffectInfo {
  value: number;
  id: string;
  name: string;
  params: StripParamInfo[];
}

export type ColorOrder = "RGB" | "RBG" | "GRB" | "GBR" | "BRG" | "BGR";

export interface DeviceConfig {
  channel: number;
  type: DmxType;
  pin: number;
  level: "HIGH" | "LOW";
  multiplier: number;
  pulse: number;
  threshold: number;
  blackout: boolean;
  // STRIP only
  length?: number;
  colorOrder?: ColorOrder;
  // STRIP and DMX_EFFECT: per-effect parameter overrides
  effects?: Record<string, Record<string, number>>;
}

export interface HardwareConfig {
  freq: number;
  ledPin: number;
  buttonPin: number;
  longPressDelay: number;
  // false (default) = WiFi radio always on, for lowest Art-Net latency and
  // tightest multi-device sync; true = re-enable modem sleep to save power.
  wifiPowerSave: boolean;
  authEnabled: boolean;
  authUser: string;
  // Write-only: GET /config always returns ""; send a non-empty value to change it.
  authPass: string;
}

export interface FullConfig {
  configVersion: number;
  _needReboot: boolean;
  hw: HardwareConfig;
  host: string;
  universe: number;
  dmx: DeviceConfig[];
  info: Info;
}

// A section-scoped POST /config body (the firmware merges partial updates).
export type ConfigPatch = Partial<Pick<FullConfig, "host" | "universe" | "dmx" | "hw">>;

export type Save = (patch: ConfigPatch) => Promise<void>;

export interface SectionProps {
  // The editable working copy lives in App (so unsaved edits survive tab
  // switches); sections read from `draft` and mutate it via `patch`.
  draft: FullConfig;
  patch: (p: Partial<FullConfig>) => void;
  save: Save;
  busy: boolean;
  // True when this section's draft differs from the last-saved baseline.
  dirty: boolean;
}

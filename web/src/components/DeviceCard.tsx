import type { ColorOrder, DeviceConfig, DmxType, Info } from "../types";
import { StripEffects } from "./StripEffects";

const COLOR_ORDERS: ColorOrder[] = ["RGB", "RBG", "GRB", "GBR", "BRG", "BGR"];

const TYPES: DmxType[] = ["BINARY", "DIMMER", "SERVO", "REPEATER", "DISABLED"];

interface Props {
  index: number;
  device: DeviceConfig;
  onChange: (d: DeviceConfig) => void;
  onRemove: () => void;
  info?: Info;
  // Status-LED / button GPIOs; a STRIP on either is disabled by the firmware.
  reservedPins?: number[];
  // True when adding another STRIP is blocked (never blocks an existing one).
  stripLimitHit?: boolean;
}

export function DeviceCard({ index, device, onChange, onRemove, info, stripLimitHit, reservedPins }: Props) {
  const stripFx = info?.strip_effects;
  const dmxFx = info?.dmx_effects;
  const stripPins = info?.strip_pins;
  const types: DmxType[] = [
    ...TYPES.slice(0, -1),
    ...(stripFx ? (["STRIP"] as DmxType[]) : []),
    ...(dmxFx ? (["DMX_EFFECT"] as DmxType[]) : []),
    "DISABLED",
  ];
  const changeType = (nt: DmxType) => {
    if (nt === "STRIP") {
      const pin = stripPins?.length ? stripPins[0] : device.pin;
      onChange({
        ...device,
        type: nt,
        pin,
        length: device.length ?? 60,
        colorOrder: device.colorOrder ?? "GRB",
      });
    } else onChange({ ...device, type: nt });
  };
  const set = <K extends keyof DeviceConfig>(k: K, v: DeviceConfig[K]) =>
    onChange({ ...device, [k]: v });
  const t = device.type;
  const hasPin = t === "BINARY" || t === "DIMMER" || t === "SERVO" || t === "STRIP";
  const hasLevel = t === "BINARY" || t === "DIMMER";

  return (
    <div class="card">
      <div class="card-head">
        <b>Device {index + 1}</b>
        <button class="iconbtn danger" type="button" onClick={onRemove}>
          Remove
        </button>
      </div>
      <div class="grid">
        <div class="field">
          <label>Type</label>
          <select value={t} onChange={(e) => changeType(e.currentTarget.value as DmxType)}>
            {types.map((x) => (
              <option
                key={x}
                value={x}
                disabled={x === "STRIP" && !!stripLimitHit && t !== "STRIP"}
              >
                {x}
              </option>
            ))}
          </select>
        </div>
        <div class="field">
          <label>{t === "DMX_EFFECT" ? "Input channel" : "Start channel"}</label>
          <input
            type="number"
            min={1}
            max={512}
            value={device.channel}
            onInput={(e) => set("channel", Number(e.currentTarget.value))}
          />
        </div>

        {hasPin && (
          <div class="field">
            <label>GPIO pin</label>
            {t === "STRIP" && stripPins?.length ? (
              <select
                value={device.pin}
                onChange={(e) => set("pin", Number(e.currentTarget.value))}
              >
                {stripPins.map((p) => (
                  <option key={p} value={p}>
                    {p}
                  </option>
                ))}
              </select>
            ) : (
              <input
                type="number"
                min={0}
                value={device.pin}
                onInput={(e) => set("pin", Number(e.currentTarget.value))}
              />
            )}
          </div>
        )}
        {hasLevel && (
          <div class="field">
            <label>Active level</label>
            <select
              value={device.level}
              onChange={(e) => set("level", e.currentTarget.value as "HIGH" | "LOW")}
            >
              <option value="HIGH">HIGH</option>
              <option value="LOW">LOW</option>
            </select>
          </div>
        )}
        {t === "BINARY" && (
          <div class="field">
            <label>On/off threshold</label>
            <input
              type="number"
              min={0}
              max={255}
              value={device.threshold}
              onInput={(e) => set("threshold", Number(e.currentTarget.value))}
            />
          </div>
        )}
        {t === "STRIP" && reservedPins?.includes(device.pin) && (
          <div class="warn">
            GPIO {device.pin} is the status LED or button pin; the firmware will disable this strip.
            Pick another pin.
          </div>
        )}
        {t === "STRIP" && (
          <>
            <div class="field">
              <label>LED count</label>
              <input
                type="number"
                min={1}
                max={300}
                value={device.length ?? 60}
                onInput={(e) => set("length", Number(e.currentTarget.value))}
              />
            </div>
            <div class="field">
              <label>Colour order</label>
              <select
                value={device.colorOrder ?? "GRB"}
                onChange={(e) => set("colorOrder", e.currentTarget.value as ColorOrder)}
              >
                {COLOR_ORDERS.map((o) => (
                  <option key={o} value={o}>
                    {o}
                  </option>
                ))}
              </select>
            </div>
          </>
        )}
        {t === "DIMMER" && (
          <>
            <div class="field">
              <label>Strobe pulse</label>
              <input
                type="number"
                min={0}
                value={device.pulse}
                onInput={(e) => set("pulse", Number(e.currentTarget.value))}
              />
            </div>
            <div class="field">
              <label>Strobe multiplier</label>
              <input
                type="number"
                min={1}
                value={device.multiplier}
                onInput={(e) => set("multiplier", Number(e.currentTarget.value))}
              />
            </div>
          </>
        )}
      </div>

      {t !== "DISABLED" && (
        <label class="chk" style="margin-top:10px">
          <input
            type="checkbox"
            checked={device.blackout}
            onChange={(e) => set("blackout", e.currentTarget.checked)}
          />{" "}
          Blackout on DMX signal loss
        </label>
      )}
      {t === "STRIP" && stripFx && (
        <StripEffects
          effects={stripFx}
          value={device.effects}
          onChange={(v) => set("effects", v)}
        />
      )}
      {t === "DMX_EFFECT" && dmxFx && (
        <StripEffects
          effects={dmxFx}
          value={device.effects}
          onChange={(v) => set("effects", v)}
        />
      )}
    </div>
  );
}

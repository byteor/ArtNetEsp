import type { StripEffectInfo } from "../types";

interface Props {
  effects: StripEffectInfo[];
  value: Record<string, Record<string, number>> | undefined;
  onChange: (v: Record<string, Record<string, number>> | undefined) => void;
}

// Collapsible group of per-effect parameter overrides. Only values that differ
// from the firmware default are kept, and empty effect objects are dropped.
export function StripEffects({ effects, value, onChange }: Props) {
  const setParam = (fx: StripEffectInfo, key: string, def: number, raw: string) => {
    const next: Record<string, Record<string, number>> = {};
    for (const [k, v] of Object.entries(value ?? {})) next[k] = { ...v };
    const cur = { ...(next[fx.id] ?? {}) };
    const n = Math.round(Number(raw));
    if (raw.trim() === "" || !Number.isFinite(n) || n === def) delete cur[key];
    else cur[key] = n;
    if (Object.keys(cur).length) next[fx.id] = cur;
    else delete next[fx.id];
    onChange(Object.keys(next).length ? next : undefined);
  };

  return (
    <details style="margin-top:10px">
      <summary>Effect settings</summary>
      {effects.map((fx) => (
        <div key={fx.id} style="margin-top:8px">
          <b>
            {fx.name} — DMX value {fx.value}
          </b>
          {fx.params.length === 0 && <div class="hint">No settings.</div>}
          <div class="grid">
            {fx.params.map((p) => {
              const v = value?.[fx.id]?.[p.key];
              return (
                <div class="field" key={p.key}>
                  <label>{p.label}</label>
                  <input
                    type="number"
                    step={1}
                    min={p.min}
                    max={p.max}
                    placeholder={String(p.default)}
                    value={v ?? ""}
                    onInput={(e) => setParam(fx, p.key, p.default, e.currentTarget.value)}
                  />
                </div>
              );
            })}
          </div>
        </div>
      ))}
    </details>
  );
}

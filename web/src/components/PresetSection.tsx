import { useState, useEffect, useCallback } from "preact/hooks";
import type { DmxPreset, Info } from "../types";
import { getPreset, savePreset, getDmxInput } from "../api";
import { ConfirmModal } from "./ConfirmModal";

interface Props {
  info?: Info;
  notify: (msg: string, error?: boolean) => void;
}

// Inputs are kept as strings so a half-typed value doesn't jump around.
interface Row {
  ch: string;
  val: string;
}

const toRows = (p: DmxPreset): Row[] =>
  Object.entries(p)
    .map(([ch, v]) => ({ ch, val: String(v) }))
    .sort((a, b) => Number(a.ch) - Number(b.ch));

const isInt = (s: string, min: number, max: number) =>
  /^\d+$/.test(s.trim()) && Number(s) >= min && Number(s) <= max;

// Returns the preset, or an error message for the first bad row.
function toPreset(rows: Row[]): DmxPreset | string {
  const out: DmxPreset = {};
  for (const r of rows) {
    if (!isInt(r.ch, 1, 512)) return `Channel "${r.ch}" must be 1-512`;
    if (!isInt(r.val, 0, 255)) return `Value for channel ${r.ch} must be 0-255`;
    const ch = String(Number(r.ch));
    if (ch in out) return `Channel ${ch} is listed twice`;
    out[ch] = Number(r.val);
  }
  return out;
}

const eq = (a: DmxPreset, b: DmxPreset) =>
  JSON.stringify(toRows(a)) === JSON.stringify(toRows(b));

// Default DMX preset: values the devices get as if a console sent them,
// whenever no Art-Net is coming in. Saved separately from the config (its own
// endpoint) and applied live - no reboot.
export function PresetSection({ info, notify }: Props) {
  const [rows, setRows] = useState<Row[] | null>(null);
  const [saved, setSaved] = useState<DmxPreset>({});
  const [loadError, setLoadError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const [confirm, setConfirm] = useState<null | "clear">(null);

  const load = useCallback(async () => {
    try {
      const p = await getPreset();
      setSaved(p);
      setRows(toRows(p));
      setLoadError(null);
    } catch (e) {
      setLoadError((e as Error).message);
    }
  }, []);

  useEffect(() => {
    void load();
  }, [load]);

  if (loadError) {
    return (
      <div class="section">
        <h2>Default preset</h2>
        <div class="warn">
          Couldn't load the preset: {loadError}. This firmware may not support presets.
        </div>
        <button class="btn" onClick={() => void load()}>
          Retry
        </button>
      </div>
    );
  }
  if (!rows) return <div class="center">Loading…</div>;

  const parsed = toPreset(rows);
  const error = typeof parsed === "string" ? parsed : null;
  const dirty = typeof parsed === "string" || !eq(parsed, saved);

  const setRow = (i: number, r: Partial<Row>) =>
    setRows(rows.map((x, j) => (j === i ? { ...x, ...r } : x)));
  const remove = (i: number) => setRows(rows.filter((_, j) => j !== i));
  const add = () => {
    const used = rows.map((r) => Number(r.ch)).filter((n) => n >= 1 && n <= 512);
    const next = used.length ? Math.min(512, Math.max(...used) + 1) : 1;
    setRows([...rows, { ch: String(next), val: "0" }]);
  };

  const store = async (p: DmxPreset, okMsg: string) => {
    setBusy(true);
    try {
      const fresh = await savePreset(p);
      setSaved(fresh);
      setRows(toRows(fresh));
      notify(okMsg);
    } catch (e) {
      notify((e as Error).message, true);
    } finally {
      setBusy(false);
    }
  };

  const capture = async () => {
    setBusy(true);
    try {
      const input = await getDmxInput();
      if (!input.received) {
        notify("No Art-Net received since boot — nothing to capture", true);
        return;
      }
      setRows(toRows(input.values));
      const n = Object.keys(input.values).length;
      notify(`Captured ${n} non-zero channel${n === 1 ? "" : "s"} — review, then Save`);
    } catch (e) {
      notify((e as Error).message, true);
    } finally {
      setBusy(false);
    }
  };

  const count = Object.keys(saved).length;
  let state: string;
  if (!count) state = "No preset saved — devices black out on DMX silence as usual.";
  else if (info?.preset_active) state = "Active now: no Art-Net is coming in.";
  else state = "Standing by: live Art-Net is in control.";

  return (
    <div class="section">
      <h2>Default preset</h2>
      <span class="hint">
        DMX values the devices get, as if a console sent them, whenever no Art-Net is
        coming in: from power-on until the first packet (also while WiFi is down) and
        after 5 s of silence. Channels not listed are 0. Devices with blackout turned
        off keep their last value once a console has been heard. Applies immediately,
        no reboot.
      </span>
      <div class="statusline">{state}</div>

      {rows.map((r, i) => (
        <div class="grid" key={i} style="grid-template-columns:1fr 1fr auto;align-items:end;margin-bottom:8px">
          <div class="field">
            {i === 0 && <label>DMX channel</label>}
            <input type="number" min={1} max={512} step={1} value={r.ch}
              onInput={(e) => setRow(i, { ch: e.currentTarget.value })} />
          </div>
          <div class="field">
            {i === 0 && <label>Value (0-255)</label>}
            <input type="number" min={0} max={255} step={1} value={r.val}
              onInput={(e) => setRow(i, { val: e.currentTarget.value })} />
          </div>
          <button class="iconbtn danger" type="button" title="Remove" onClick={() => remove(i)}>
            ✕
          </button>
        </div>
      ))}
      {!rows.length && <div class="hint">No channels yet.</div>}
      {error && <div class="warn">{error}</div>}

      <div class="actions" style="margin:10px 0">
        <button class="btn ghost sm" type="button" disabled={busy || rows.length >= 512} onClick={add}>
          + Add channel
        </button>
        <button class="btn secondary sm" type="button" disabled={busy} onClick={() => void capture()}>
          Capture current input
        </button>
      </div>

      <div class="actions">
        <button class="btn" disabled={busy || !dirty || !!error}
          onClick={() => typeof parsed !== "string" && void store(parsed, "Preset saved")}>
          {dirty ? "Save preset" : "Saved"}
        </button>
        <button class="btn danger" disabled={busy || (!count && !rows.length)} onClick={() => setConfirm("clear")}>
          Clear preset
        </button>
      </div>

      {confirm === "clear" && (
        <ConfirmModal
          title="Clear the default preset?"
          danger
          body="Devices will go back to blacking out on DMX silence."
          confirmLabel="Clear"
          onConfirm={() => {
            setConfirm(null);
            void store({}, "Preset cleared");
          }}
          onCancel={() => setConfirm(null)}
        />
      )}
    </div>
  );
}

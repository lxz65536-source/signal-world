// Lightweight renderer-side snapshot mirror (no JS simulation engine).
import { preset } from './settings.mjs';

export const step = 48;
export const turnUnit = Math.PI / 2;
export const side = 2 ** 26;
export const kinds = ['linear', 'sum', 'mix', 'latch'];
export const defaults = {
  seed: 173, scenario: 'demo', count: 42, ...preset,
  jitterSeconds: 10, jitterPercent: 5, latchMode: 'on', noise: 1e-4
};

const geometry = [null, null, 2, 3, 4].map(n => n && Array.from({ length: 4 }, (_, h) =>
  Array.from({ length: n }, (_, i) => {
    const a = h * turnUnit + i * 2 * Math.PI / n;
    return [Math.abs(Math.cos(a)) < 1e-14 ? 0 : Math.cos(a), Math.abs(Math.sin(a)) < 1e-14 ? 0 : Math.sin(a)];
  })));

export function positionPorts(d) {
  const ports = d.ports, n = ports.length;
  const row = geometry[n][d.heading ?? (Math.round(d.angle / turnUnit) & 3)];
  const dx = d.x, dy = d.y, r = d.r;
  for (let i = 0; i < n; i++) {
    const p = ports[i], pair = row[i];
    p.nx = pair[0]; p.ny = pair[1]; p.x = dx + r * pair[0]; p.y = dy + r * pair[1];
  }
}

const fields = 14;
const full = { size: 1 }, empty = { size: 0 };
function makeDevice(d) {
  const n = d.kind === 'latch' ? 4 : d.kind === 'linear' ? 2 : 3;
  d.ports = [];
  for (let index = 0; index < n; index++) {
    d.ports.push({ device: d.id, index, owner: d, angle: index * 2 * Math.PI / n, peer: null });
  }
  return d;
}

export class Mirror {
  constructor() {
    this.list = new Map();
    this.devices = [];
    this.history = [];
    this.version = 0;
    this.lookup = new Map();
    this.lookupDirty = false;
    const at = (x, y) => {
      if (this.lookupDirty) {
        this.lookup.clear();
        const ds = this.devices;
        for (let i = 0; i < ds.length; i++) this.lookup.set(ds[i].row * side + ds[i].col, ds[i]);
        this.lookupDirty = false;
      }
      return this.lookup.get(Math.floor(y / step) * side + Math.floor(x / step));
    };
    this.grid = { step, side, at, snap: x => (Math.floor(x / step) + 0.5) * step };
  }
  get(id) { this.expand(); return this.list.get(id); }
  expand() {
    if (!this.fast) return;
    const frame = this.compactFrame;
    this.fast = this.compactFrame = null;
    this.accept(frame);
  }
  acceptOverview(frame, overview) {
    overview.set(frame);
    this.fast = overview;
    this.compactFrame = { ...frame, buffer: overview.data.buffer };
    const { buffer, count, gridBytes, history, selected, ...props } = frame;
    Object.assign(this, props);
    this.grid.bytes = gridBytes;
    this.detailId = undefined;
    if (history) this.history = history;
    this.version++;
  }
  clear(x, y) { this.expand(); return x >= 0 && x < this.width && y >= 0 && y < this.height && !this.grid.at(x, y); }
  accept(frame) {
    this.fast = this.compactFrame = null;
    const { buffer, count, gridBytes, history, selected, ...props } = frame;
    const data = new Uint32Array(buffer), float = new Float32Array(buffer);
    Object.assign(this, props);
    this.grid.bytes = gridBytes;
    if (history) this.history = history;
    this.version++;
    const first = this.version === 1;
    const tones = frame.mode === 'frequency' || frame.mode === 'amplitude';
    let pos = 0;
    const list = this.list, devices = this.devices;
    this.lookupDirty = true;
    for (let i = 0; i < count; i++, pos += fields) {
      const id = data[pos], flags = data[pos + 3];
      let d = first ? undefined : list.get(id);
      if (!d) {
        d = makeDevice({ id, r: 22, kind: kinds[flags & 3] });
        list.set(id, d);
      }
      devices[i] = d;
      d.version = this.version;
      if (d.kind === 'latch') d.level = ((flags >>> 28) & 3) - 1;
      d.pinned = !!(flags & 256); d.forward = !!(flags & 512); d.turn = !!(flags & 1024);
      const col = data[pos + 1], row = data[pos + 2], heading = (flags >> 2) & 3, angle = heading * turnUnit;
      if (d.col !== col || d.row !== row || d.angle !== angle) {
        d.heading = heading; d.angle = angle; d.col = col; d.row = row;
        d.x = (col + 0.5) * step; d.y = (row + 0.5) * step;
        positionPorts(d);
      }
      d.born = data[pos + 7]; d.rootId = data[pos + 8]; d.generation = data[pos + 9];
      if (tones) { d.hz = data[pos + 10] - 1; d.amp = float[pos + 11]; }
      if (frame.mode === 'wear') d.wear = float[pos + 12];
      for (const p of d.ports) {
        p.broken = !!(flags & (1 << (12 + p.index)));
        p.spectrum = flags & (1 << (16 + p.index)) ? full : empty;
        p.peer = null;
      }
    }
    devices.length = count;
    if (list.size > count) for (const [id, d] of list) if (d.version !== this.version) list.delete(id);
    pos = 0;
    for (const d of devices) {
      const flags = data[pos + 3];
      for (const p of d.ports) {
        const wire = data[pos + (p.index === 3 ? 13 : 4 + p.index)];
        if (!wire) continue;
        const q = list.get(wire).ports[(flags >>> (20 + 2 * p.index)) & 3];
        p.peer = q; q.peer = p;
      }
      pos += fields;
    }
    if (selected) {
      const { ports, ...info } = selected, d = list.get(selected.id);
      if (d) {
        Object.assign(d, info);
        for (const p of d.ports) Object.assign(p, ports[p.index]);
      }
    }
    this.detailId = selected?.id;
  }
}

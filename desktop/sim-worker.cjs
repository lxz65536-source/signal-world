'use strict';
const path = require('node:path');
const core = require(path.join(__dirname, '..', 'core', 'build', 'signal_core.node'));

let handle = null;
let epoch = 0;
let record = null;
let speed = Infinity;
let playing = false;
let pending = false;
let seq = 0;
let then = 0;
let accum = 0;
let finished = false;
let lastTick = 0;
let lastInitial = null;

const pump = new MessageChannel();

function replayEdits() {
  if (!record) return;
  const s = core.summary(handle);
  lastTick = s.tick;
  while (record.queue[record.i]?.tick === lastTick) {
    core.edit(handle, record.queue[record.i++]);
  }
}

function advance() {
  core.step(handle, 1);
  lastTick++;
  if (record) {
    replayEdits();
    if (lastTick >= record.stop) {
      record = null;
      playing = false;
      finished = true;
      postMessage({ type: 'finished', epoch });
    }
  }
}

function wake() {
  if (pending || !playing) return;
  pending = true;
  if (speed === Infinity) pump.port2.postMessage(0);
  else setTimeout(run, Math.max(1, Math.min(16, (1 - accum) / (speed * 0.03))));
}

function run() {
  pending = false;
  if (!playing || !handle) return;
  const now = performance.now(), until = now + 4;
  if (speed === Infinity) {
    do { advance(); } while (playing && performance.now() < until);
  } else {
    accum += Math.max(0, Math.min(200, now - then)) * speed * 0.03;
    while (accum >= 1 && playing) {
      accum--;
      advance();
      if (performance.now() >= until) break;
    }
  }
  then = now;
  wake();
}

pump.port1.onmessage = run;

function resetClock() {
  accum = 0;
  then = performance.now();
}

self.onmessage = ({ data: msg }) => {
  if (msg.type === 'start') {
    epoch = msg.epoch;
    if (msg.replay && handle && lastTick > 0) {
      record = { queue: core.actions(handle), stop: lastTick, i: 0 };
    } else {
      record = null;
    }
    if (handle) { core.destroy(handle); handle = null; }
    const cfg = record && lastInitial ? lastInitial : msg.config;
    lastInitial = { ...cfg };
    handle = core.create(cfg);
    if (msg.stressCount) {
      core.stress(handle, msg.stressCount, cfg.seed || 176);
    }
    lastTick = core.summary(handle).tick;
    if (record) replayEdits();
    seq++;
    playing = false;
    finished = false;
    resetClock();
    return;
  }
  if (msg.epoch !== epoch || !handle) return;
  if (msg.type === 'clock') {
    speed = msg.speed;
    if (msg.explicit) finished = false;
    playing = msg.running && !finished;
    resetClock();
    wake();
  } else if (msg.type === 'step') {
    playing = false;
    advance();
  } else if (msg.type === 'edit') {
    if (record) { record = null; postMessage({ type: 'interrupted', epoch }); }
    const ok = core.edit(handle, msg.action);
    if (!ok && msg.action.type !== 'move') {
      postMessage({ type: 'rejected', epoch, action: msg.action.type });
    }
    seq++;
  } else if (msg.type === 'frame') {
    const buffer = msg.buffer;
    if (msg.tick === lastTick && msg.seq === seq && !msg.force) {
      postMessage({ type: 'skip', epoch, buffer }, buffer ? [buffer] : []);
      return;
    }
    const data = core.pack(handle, msg);
    if (data.selected?.ports) {
      for (const p of data.selected.ports) {
        p.spectrum = new Map(p.spectrumEntries);
        delete p.spectrumEntries;
      }
    }
    lastTick = data.tick;
    const transfers = [data.buffer];
    if (data.heat) transfers.push(data.heat.buffer);
    if (data.field) transfers.push(data.field.buffer, data.nearest.buffer);
    postMessage({ type: 'frame', epoch, seq, data }, transfers);
  }
};

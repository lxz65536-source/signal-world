import assert from 'node:assert/strict';
import test from 'node:test';
import { createRequire } from 'node:module';
import { Mirror } from '../desktop/mirror.mjs';
import { Overview } from '../desktop/overview.mjs';
import { assignComponents, groupColor } from '../desktop/layers.mjs';

const require = createRequire(import.meta.url);
const core = require('./build/signal_core.node');

test('随机开局、确定性重演与参数漂移在 C++17 内核下完全一致', () => {
  const cfg = { scenario: 'random', count: 42, seed: 173 };
  const a = core.create(cfg);
  const b = core.create(cfg);
  try {
    for (let t = 0; t < 304; t++) {
      if (t === 11) {
        const act = { type: 'config', key: 'motion', value: 1.25 };
        assert.equal(core.edit(a, act), true);
        assert.equal(core.edit(b, act), true);
      }
      core.step(a, 1);
      core.step(b, 1);
    }
    const sa = core.summary(a), sb = core.summary(b);
    assert.deepEqual(sa, sb);
    assert.equal(sa.jitterCount, 1);
    assert.ok(sa.stats.birth > 0);
  } finally {
    core.destroy(a);
    core.destroy(b);
  }
});

test('关闭噪声后空谱开局保持沉默，开启噪声后正常激发与生长', () => {
  const silent = core.create({ scenario: 'random', count: 42, seed: 173, noise: 0 });
  const noisy = core.create({ scenario: 'random', count: 42, seed: 173, noise: 1e-4 });
  try {
    core.step(silent, 120);
    core.step(noisy, 120);
    assert.equal(core.summary(silent).stats.pulse, 0);
    assert.equal(core.summary(silent).stats.birth, 0);
    assert.ok(core.summary(noisy).stats.pulse > 0);
  } finally {
    core.destroy(silent);
    core.destroy(noisy);
  }
});

test('手动添加、连线、切断与删除编辑操作正常工作并记录于回放队列', () => {
  const h = core.create({ scenario: 'random', count: 0, attraction: 0, noise: 1e-4 });
  try {
    const cx = (2 ** 25) * 48 + 24;
    assert.equal(core.edit(h, { type: 'add', kind: 'linear', x: cx, y: cx }), true);
    assert.equal(core.edit(h, { type: 'add', kind: 'latch', x: cx + 96, y: cx }), true);
    assert.equal(core.edit(h, { type: 'wire', id: 1, port: 0, other: 2, target: 0 }), true);
    core.step(h, 2);
    assert.equal(core.summary(h).stats.pulse, 1);
    assert.equal(core.edit(h, { type: 'cut', id: 1, port: 0 }), true);
    assert.equal(core.edit(h, { type: 'remove', id: 2 }), true);
    assert.equal(core.summary(h).count, 1);
    assert.equal(core.actions(h).length, 5);
  } finally {
    core.destroy(h);
  }
});

test('C++ pack 输出与 Mirror / Overview 并查集着色及放大还原逐项一致', () => {
  const h = core.create({ scenario: 'random', count: 42, seed: 176 });
  const fast = new Overview(), mirror = new Mirror(), ref = new Mirror();
  try {
    for (let k = 0; k < 180; k++) {
      core.step(h, 1);
      if (k % 15) continue;
      const frame = core.pack(h, { mode: 'network', overview: true });
      ref.accept(frame);
      mirror.acceptOverview(frame, fast);
      assert.deepEqual(fast.network, assignComponents(ref.devices));
      for (let i = 0; i < frame.count; i++) {
        const d = ref.devices[i], root = fast.parent[i] < 0 ? i : fast.parent[i];
        assert.equal(-fast.parent[root], d.groupSize);
        assert.equal(fast.min[root], d.component);
        const c = d.groupSize === 1 ? 0xcdd3e0 : parseInt(groupColor(d.component).slice(1), 16);
        assert.equal(fast.vertices[3 * i + 2], c);
      }
      mirror.expand();
      assert.deepEqual(
        mirror.devices.map(d => d.ports.map(p => p.peer?.device)),
        ref.devices.map(d => d.ports.map(p => p.peer?.device))
      );
    }
  } finally {
    core.destroy(h);
  }
});

test('50,000 台压力初态可正常构造、推进并打包快照', () => {
  const h = core.create({ scenario: 'random', count: 0 });
  try {
    core.stress(h, 50000, 176);
    core.step(h, 2);
    const fr = core.pack(h, { mode: 'network', overview: true });
    assert.ok(fr.count >= 50000);
    assert.equal(fr.buffer.byteLength, fr.count * 14 * 4);
  } finally {
    core.destroy(h);
  }
});

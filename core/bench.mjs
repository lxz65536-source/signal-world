import { createRequire } from 'node:module';
const require = createRequire(import.meta.url);
const core = require('./build/signal_core.node');

const targets = process.argv.slice(2).map(Number).filter(Boolean);
const sizes = targets.length ? targets : [50000, 100000];

for (const n of sizes) {
  const h = core.create({ count: 0, scenario: 'random' });
  const tBuild = performance.now();
  core.stress(h, n, 176);
  const buildMs = performance.now() - tBuild;
  core.step(h, 1); // warmup
  const steps = 10;
  let stepMs = 0, packMs = 0;
  for (let i = 0; i < steps; i++) {
    const t0 = performance.now();
    core.step(h, 1);
    const t1 = performance.now();
    core.pack(h, { mode: 'network', overview: true });
    const t2 = performance.now();
    stepMs += t1 - t0;
    packMs += t2 - t1;
  }
  const s = core.summary(h);
  const avgStep = stepMs / steps, avgPack = packMs / steps;
  console.log(
    `N=${s.count.toLocaleString()} (init ${buildMs.toFixed(0)}ms) | ` +
    `step ${avgStep.toFixed(2)}ms | pack ${avgPack.toFixed(2)}ms | ` +
    `total ${(avgStep + avgPack).toFixed(2)}ms (${(1000 / (avgStep + avgPack)).toFixed(1)} FPS)`
  );
  core.destroy(h);
}

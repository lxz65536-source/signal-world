'use strict';
const path = require('node:path');
const core = require(path.join(__dirname, '..', 'core', 'build', 'signal_core.node'));

self.onmessage = ({ data: { config, ticks } }) => {
  const h = core.create(config, 1);
  let next = performance.now() + 200;
  let tick = 0;
  while (tick < ticks) {
    const batch = Math.min(8, ticks - tick);
    core.step(h, batch);
    tick += batch;
    if (performance.now() >= next && tick < ticks) {
      postMessage({ tick });
      next = performance.now() + 200;
    }
  }
  const fr = core.pack(h, { mode: 'type', overview: false });
  const { birth, break: broken, release, burst, shared } = fr.stats;
  postMessage({ tick: ticks, types: fr.counts, total: fr.count, birth, broken, release, burst, shared });
  core.destroy(h);
};

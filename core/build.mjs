// Build core/build/signal_core.node with MinGW-w64 g++ (GCC 9.3.0).
// No MSVC, CMake, or node-gyp required; the resulting .node works in both Node.js and Electron.
import { spawnSync } from 'node:child_process';
import { mkdirSync, existsSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = dirname(dirname(fileURLToPath(import.meta.url)));
const coreDir = join(root, 'core');
const outDir = join(coreDir, 'build');
mkdirSync(outDir, { recursive: true });

const gxx = process.env.CXX || 'C:\\Xilinx\\Vivado\\2023.2\\tps\\mingw\\9.3.0\\win64.o\\nt\\bin\\g++.exe';
const napiInclude = join(root, 'node_modules', 'node-api-headers', 'include');
if (!existsSync(napiInclude)) {
  throw new Error('node-api-headers not found. Run npm install first.');
}

const outFile = join(outDir, 'signal_core.node');
const args = [
  '-O3', '-std=c++17', '-march=native', '-shared',
  '-DNDEBUG',
  `-I${napiInclude}`,
  `-I${coreDir}`,
  join(coreDir, 'engine.cpp'),
  join(coreDir, 'phase.cpp'),
  join(coreDir, 'predictive.cpp'),
  join(coreDir, 'addon.cpp'),
  '-static-libgcc', '-static-libstdc++',
  '-Wl,-Bstatic', '-lpthread', '-Wl,-Bdynamic',
  '-o', outFile
];

console.log('Compiling', outFile);
const t0 = performance.now();
const res = spawnSync(gxx, args, { stdio: 'inherit' });
if (res.error) throw res.error;
if (res.status !== 0) process.exit(res.status);
console.log(`Built ${outFile} in ${((performance.now() - t0) / 1000).toFixed(2)}s`);

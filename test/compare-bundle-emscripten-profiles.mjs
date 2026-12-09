import { createRequire } from 'node:module';
import { resolve } from 'node:path';

const [scalarPath, simdPath] = process.argv.slice(2);
if (!scalarPath || !simdPath) {
  console.error('usage: node compare-bundle-emscripten-profiles.mjs SCALAR.js SIMD.js');
  process.exit(64);
}

const require = createRequire(import.meta.url);
const crypto = require('node:crypto');
const decoder = new TextDecoder();
// Preserve the existing reviewed exclusions for private time-seeded generators.
// Both descriptors still execute in every registry run; host controls do not
// broaden or remove this separately maintained exclusion policy.
const crossProfilePixelExclusions = new Set(['delaygrab', 'partik0l']);

function cString(module, pointer) {
  let end = pointer;
  while (module.HEAPU8[end] !== 0) ++end;
  return decoder.decode(module.HEAPU8.subarray(pointer, end));
}

async function load(path) {
  const createBundleRegistry = require(resolve(path));
  const calls = { clock: 0, entropy: 0, bytes: 0 };
  const module = await createBundleRegistry();
  const api = {
    run: module._f0r_bundle_emscripten_run,
    count: module._f0r_bundle_emscripten_output_count,
    digestAt: module._f0r_bundle_emscripten_output_digest_at,
    idAt: module._f0r_bundle_emscripten_output_id_at,
  };
  if (Object.values(api).some((value) => typeof value !== 'function'))
    throw new Error(`missing registry comparison exports in ${path}`);
  return { module, api, calls };
}

function run(label, loaded) {
  const originalNow = Date.now;
  const originalFill = crypto.randomFillSync;
  let entropy = 1;
  // Emscripten's Node host imports use these APIs. Scope the fixed clock and
  // resettable entropy stream to this synchronous run and always restore them.
  Date.now = () => { ++loaded.calls.clock; return 1700000000000; };
  crypto.randomFillSync = (buffer) => {
    const bytes = new Uint8Array(buffer.buffer, buffer.byteOffset, buffer.byteLength);
    for (let i = 0; i < bytes.length; ++i) {
      entropy ^= entropy << 13; entropy ^= entropy >>> 17; entropy ^= entropy << 5;
      bytes[i] = entropy & 255;
    }
    ++loaded.calls.entropy; loaded.calls.bytes += bytes.length;
    return buffer;
  };
  try {
    if (loaded.api.run() !== 0)
      throw new Error(`${label} registry execution failed`);
  } finally {
    Date.now = originalNow;
    crypto.randomFillSync = originalFill;
  }
  const count = loaded.api.count();
  return Array.from({ length: count }, (_, index) => ({
    id: cString(loaded.module, loaded.api.idAt(index)),
    digest: loaded.api.digestAt(index) >>> 0,
  }));
}

const scalar = await load(scalarPath);
const simd = await load(simdPath);
const scalarFirst = run('scalar first', scalar);
const scalarSecond = run('scalar second', scalar);
const simdFirst = run('SIMD first', simd);
const simdSecond = run('SIMD second', simd);
for (const [profile, loaded] of [['scalar', scalar], ['SIMD', simd]]) {
  console.log(`controlled host imports ${profile}: clock=${loaded.calls.clock} entropy=${loaded.calls.entropy} bytes=${loaded.calls.bytes}`);
}

if (scalarFirst.length !== simdFirst.length || scalarFirst.length !== scalarSecond.length ||
    scalarFirst.length !== simdSecond.length)
  throw new Error('profile descriptor counts differ');

const excluded = new Set();
for (let index = 0; index < scalarFirst.length; ++index) {
  const scalarEntry = scalarFirst[index];
  const simdEntry = simdFirst[index];
  if (scalarEntry.id !== simdEntry.id)
    throw new Error(`profile descriptor ID mismatch at index=${index}: ${scalarEntry.id} != ${simdEntry.id}`);
  if (crossProfilePixelExclusions.has(scalarEntry.id)) {
    excluded.add(scalarEntry.id);
    continue;
  }
  if (scalarEntry.digest !== scalarSecond[index].digest ||
      simdEntry.digest !== simdSecond[index].digest)
    throw new Error(`unexpected non-deterministic output: id=${scalarEntry.id}`);
  if (scalarEntry.digest !== simdEntry.digest)
    throw new Error(`SIMD output mismatch: id=${scalarEntry.id} scalar=${scalarEntry.digest} simd=${simdEntry.digest}`);
}

if (excluded.size !== crossProfilePixelExclusions.size)
  throw new Error('a reviewed cross-profile exclusion is missing from the registry');
console.log(`bundle profile parity passed descriptors=${scalarFirst.length} cross-profile-excluded=${excluded.size} ids=${[...excluded].join(',')}`);

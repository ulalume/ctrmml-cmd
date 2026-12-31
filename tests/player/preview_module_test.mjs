// Checks ctrmml_preview.wasm, instantiated as an AudioWorkletProcessor would,
// against ctrmml_player.wasm.
//
//   node preview_module_test.mjs <wasm-build-dir>

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';

const buildDir = process.argv[2];
const BLOCK = 128;
const FM_INSTRUMENT = '710d33015f995f940505050702020202111111a600000000232d26003230';
const PSG_ENVELOPE = '2f231501162738020400';
const MODES = [
  { name: 'FM', mode: 0, load: 'preview_load_fm', data: FM_INSTRUMENT },
  { name: 'PSG tone', mode: 1, load: 'preview_load_psg', data: PSG_ENVELOPE },
  { name: 'PSG noise', mode: 3, load: 'preview_load_psg', data: PSG_ENVELOPE },
];

const compile = (file) => new WebAssembly.Module(fs.readFileSync(path.join(buildDir, file)));
const previewModule = compile('ctrmml_preview.wasm');
const playerModule = compile('ctrmml_player.wasm');

function instantiate(module) {
  const imports = {};
  for (const entry of WebAssembly.Module.imports(module)) {
    assert.equal(entry.module, 'wasi_snapshot_preview1');
    (imports[entry.module] ??= {})[entry.name] = () => 0;
  }
  const { exports } = new WebAssembly.Instance(module, imports);
  exports._initialize();
  return exports;
}

function toInbox(wasm, bytes) {
  const pointer = wasm.player_inbox(bytes.length);
  assert.notEqual(pointer, 0);
  new Uint8Array(wasm.memory.buffer, pointer, bytes.length).set(bytes);
  return pointer;
}

function render(wasm, seconds, rate) {
  const samples = [];
  for (let frames = 0; frames < seconds * rate; frames += BLOCK) {
    samples.push(...new Float32Array(wasm.memory.buffer, wasm.player_render(BLOCK), BLOCK * 2));
  }
  return samples;
}

const rms = (samples) => Math.sqrt(samples.reduce((sum, sample) => sum + sample * sample, 0) / samples.length);

function startNote(wasm, { mode, load, data }, note, rate) {
  assert.equal(wasm.player_init(rate), 1);
  wasm.preview_init(rate);
  const bytes = Buffer.from(data, 'hex');
  wasm[load](toInbox(wasm, bytes), bytes.length);
  wasm.preview_set_mode(mode);
  wasm.preview_note_on(note, 100);
}

const exportNames = (module) => WebAssembly.Module.exports(module).map(({ name, kind }) => `${kind} ${name}`).sort();
assert.deepEqual(exportNames(previewModule), exportNames(playerModule));

const preview = instantiate(previewModule);
const player = instantiate(playerModule);

for (const rate of [44100, 48000]) {
  for (const instrument of MODES) {
    for (const note of [36, 60, 84]) {
      const [level, expected] = [preview, player].map((wasm) => {
        startNote(wasm, instrument, note, rate);
        return rms(render(wasm, 0.5, rate));
      });
      const label = `${instrument.name} note ${note} at ${rate} Hz: ${level.toFixed(5)}, player ${expected.toFixed(5)}`;
      console.log(label);
      assert.ok(expected > 0.001, label);
      assert.ok(Math.abs(level / expected - 1) < 0.03, label);
      preview.preview_note_off(note);
      render(preview, 2, rate);
      assert.ok(render(preview, 0.1, rate).every((sample) => sample === 0), `silence after ${label}`);
    }
  }
}

function assertRefused(result) {
  assert.equal(result, 1);
  const bytes = new Uint8Array(preview.memory.buffer, preview.player_last_error(), preview.player_last_error_size());
  assert.equal(new TextDecoder().decode(bytes), 'this module does not play songs');
  assert.equal(preview.player_is_playing(), 0);
  assert.equal(preview.player_ticks(), 0);
}
toInbox(preview, new Uint8Array(1000));
assertRefused(preview.player_load(1000, 0));
assertRefused(preview.player_relink(1000));

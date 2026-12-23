// Runs a script of player_script.cpp on ctrmml_player.wasm, instantiated as an
// AudioWorkletProcessor would, with songs that ctrmml_cmd.js compiles and packs.
//
//   node player_script.mjs <wasm-build-dir> <script>

import fs from 'node:fs';
import path from 'node:path';

const [buildDir, scriptPath] = process.argv.slice(2);
const scriptDir = path.dirname(path.resolve(scriptPath));

async function loadCompiler() {
  const js = fs.readFileSync(path.join(buildDir, 'ctrmml_cmd.js'), 'utf8');
  const wasm = fs.readFileSync(path.join(buildDir, 'ctrmml_cmd.wasm'));
  const fetchWasm = async () => new Response(wasm, { headers: { 'Content-Type': 'application/wasm' } });
  return new Function('fetch', `${js}\nreturn createCtrmmlModule;`)(fetchWasm)();
}

function copyToMemfs(mod, file) {
  mod.FS.mkdirTree(path.dirname(file));
  mod.FS.writeFile(file, fs.readFileSync(file));
}

function packSong(mod, file) {
  const text = fs.readFileSync(file, 'utf8');
  for (const [, quoted, plain] of text.matchAll(/@\d+\s+pcm\s+(?:"([^"]+)"|(\S+))/gi)) {
    const sample = path.resolve(path.dirname(file), quoted ?? plain);
    if (fs.existsSync(sample)) copyToMemfs(mod, sample);
  }
  const toC = (string) => {
    const size = mod.lengthBytesUTF8(string) + 1;
    const pointer = mod._malloc(size);
    mod.stringToUTF8(string, pointer, size);
    return pointer;
  };
  const size = mod._malloc(4);
  const failed = mod._ctrmml_cmd_wasm_compile(toC(text), toC(path.dirname(file)));
  const song = failed ? 0 : mod._ctrmml_cmd_wasm_pack_song(size);
  if (!song) throw new Error(mod.UTF8ToString(mod._ctrmml_cmd_wasm_get_last_error()));
  return mod.HEAPU8.slice(song, song + mod.HEAPU32[size >> 2]);
}

function instantiatePlayer() {
  const module = new WebAssembly.Module(fs.readFileSync(path.join(buildDir, 'ctrmml_player.wasm')));
  const imports = {};
  for (const entry of WebAssembly.Module.imports(module)) {
    (imports[entry.module] ??= {})[entry.name] = () => 0; // no environment, clock or files
  }
  const { exports } = new WebAssembly.Instance(module, imports);
  exports._initialize();
  return exports;
}

const compiler = await loadCompiler();
const player = instantiatePlayer();
let song = new Uint8Array();

function toInbox(bytes) {
  const pointer = player.player_inbox(bytes.length);
  new Uint8Array(player.memory.buffer, pointer, bytes.length).set(bytes);
  return pointer;
}

function lastError() {
  const bytes = new Uint8Array(player.memory.buffer, player.player_last_error(), player.player_last_error_size());
  return new TextDecoder().decode(bytes);
}

function render(frames, count) {
  let hash = 2166136261;
  for (; count > 0; count--) {
    const samples = new Uint32Array(player.memory.buffer, player.player_render(frames), frames * 2);
    for (const word of samples) hash = Math.imul(hash ^ word, 16777619);
    for (const word of [player.player_is_playing(), player.player_ticks()]) hash = Math.imul(hash ^ word, 16777619);
  }
  const hex = (hash >>> 0).toString(16).padStart(8, '0');
  return `: ${hex} playing ${player.player_is_playing()} ticks ${player.player_ticks()} ${lastError()}`;
}

const special = {
  song: (file) => { song = packSong(compiler, path.resolve(scriptDir, file)); },
  bytes: (hex) => { song = Buffer.from(hex, 'hex'); },
  player_load: (tick) => { toInbox(song); return `: ${player.player_load(song.length, tick)} ${lastError()}`; },
  player_relink: () => { toInbox(song); return `: ${player.player_relink(song.length)} ${lastError()}`; },
  preview_load_fm: (hex) => { player.preview_load_fm(toInbox(Buffer.from(hex, 'hex')), hex.length / 2); },
  preview_load_psg: (hex) => { player.preview_load_psg(toInbox(Buffer.from(hex, 'hex')), hex.length / 2); },
  render: (args) => render(...args.split(' ').map(Number)),
};

for (const line of fs.readFileSync(scriptPath, 'utf8').split('\n')) {
  if (!line || line.startsWith('#')) continue;
  const [, command, args] = line.match(/^(\S+) ?(.*)$/);
  const run = special[command] ?? ((numbers) => { player[command](...numbers.split(' ').map(Number)); });
  console.log(line + (run(args) ?? ''));
}

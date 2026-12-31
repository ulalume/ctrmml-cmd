# ctrmml-cmd

CLI for ctrmml playback, export, and highlight streaming.

## Subcommands

- `play <path>` or `play --stdin --path <path>`
  - Options:
    - `--start line:col` (play from cursor; uses nearest event at/after this position)
    - `--follow` (emit highlight updates while playing)
    - `--hot-reload` (with `--stdin`: read [frames](#hot-reload-frames) with versions of the song and swap them in while playing)
    - `--chip-type ym2612|ym3438` (ladder DAC by default, or clean YM3438 output)
- `stop`
- `export <path>` or `export --stdin --path <path>`
  - `--vgm` or `--wav`
  - `--out <path>` (defaults to same dir/name with .vgm/.wav)
  - `--chip-type ym2612|ym3438` (applies to WAV rendering; default `ym2612`)
  - `--info` (print the [size and length](#info-output) of the VGM file instead of writing one)
- `mdslink [options] <input files...>`
  - Options:
    - `-o <mdsseq.bin> <mdspcm.bin>` or `--output <mdsseq.bin> <mdspcm.bin>`
    - `-i <mdsseq.inc>` or `--asm-header <mdsseq.inc>`
    - `-h <mdsseq.h>` or `--c-header <mdsseq.h>`
    - `--text <input.mml> <file>` (use the text of `file` for an input)
  - Inputs can be `.mml` or `.mds`
  - Outputs default to `mdsseq.bin` and `mdspcm.bin` in the current working directory
  - `--info` (print the [sizes](#info-output) instead of writing files)
- `quickrom [--out <rom.bin>] <input files...>`
  - Generates `mdsseq/mdspcm` from the given `.mml/.mds` inputs and patches them into a template ROM.
  - `--text <input.mml> <file>` (use the text of `file` for an input)
  - `--info` (print the [sizes](#info-output) instead of writing a ROM)
- `check <path>` or `check --stdin --path <path>`
  - Options:
    - `--json` (emit a JSON report with `errors` and `warnings`; can appear before or after the path)
- `tracks <path>` or `tracks --stdin --path <path>`
  - Prints the events of the tracks as JSON.

## Info output

`ctrmml-cmd export <path> --info` prints one JSON object:

```json
{"size":123456,"pcm_size":100000,"intro_samples":44100,"loop_samples":882000,"pass_samples":882000,"lines_up":true}
```

- `size` and `pcm_size` are bytes of the VGM file, the others samples at 44100 Hz.
- `intro_samples` lasts up to the loop, or to the end without one.
- `loop_samples` and `pass_samples` are 0 without a loop. Every channel has looped once after `pass_samples`.
- `lines_up` is false if the channels are not back at the same places at the end of the loop.

`mdslink --info` and `quickrom --info` print the bytes of their output in the last line. The size of a ROM has unused bytes, that of `mdslink` its headers:

```json
{"size":90994,"driver_size":32768,"song_size":1706,"pcm_size":25457}
```

## Highlight output (when `--follow`)

JSON lines to stdout:

```json
{
  "type": "highlight",
  "ticks": 1234,
  "positions": [
    { "line": 10, "col": 5 },
    { "line": 12, "col": 20 }
  ]
}
```

- `line` and `col` are 0-based, matching `InputRef` (`get_line`, `get_column`).
- Multiple positions represent simultaneous tracks.

If followed playback stops because the renderer raises an error, the native CLI
emits one final JSON line:

```json
{"type":"playback_error","message":"Panning not supported for PSG channels"}
```

## Hot reload frames

With `--hot-reload`, stdin carries frames:

- `UPDATE <bytes>\n<mml>\n`: a version of the song. Playback starts with the first one.
- `MUTE <chip id> <mask>\n`: silences the channels whose bits are set in `mask`, in place of the last mask of that chip. It holds until the process ends and may come before the first `UPDATE`. Both numbers are decimal.
  - Chip 0 is the PSG: bits 0 to 2 are the tone channels, bit 3 is the noise channel.
  - Chip 2 is the YM2612: bits 0 to 5 are the FM channels, with the DAC in bit 5.
- `END\n`: no more frames follow. The song plays on.

A malformed frame is reported on stderr, and no frame after it is read.

## Check JSON output

`ctrmml-cmd check --json <path>` prints a single JSON object to stdout:

```json
{
  "ok": false,
  "errors": [
    {
      "message": "missing pcm sample: mypcm/909-2.wav",
      "path": "song.mml",
      "line": 1,
      "col": 11,
      "length": 14,
      "code": "pcm_missing"
    }
  ],
  "warnings": [
    {
      "message": "slur may not affect articulation of previous note",
      "path": "song.mml",
      "line": 2,
      "col": 6,
      "length": 0,
      "code": "parse_warning"
    }
  ]
}
```

## Tracks JSON output

`ctrmml-cmd tracks <path>` prints a single JSON object to stdout:

```json
{
  "ppqn": 24,
  "tracks": [
    {
      "id": 0,
      "length": 96,
      "loop_start": 24,
      "loop_length": 72,
      "events": [[0, 36, 24, 12, 0, 1, 3, 15]]
    }
  ]
}
```

- An event is `[tick, note, on_time, volume, transpose, instrument, line, col]`, with times in ticks and an `on_time` of 0 for a rest.
- `line` and `col` are 0-based, `col` in bytes; both are -1 without a position.
- `loop_start` is -1 for a track without a loop.
- For a song that does not compile it prints `{"error":"..."}` and exits with 1.

## STDIN mode

Use `--stdin --path <path>` when you want to pass MML via stdin. The `--path` value is used as the base path for resolving relative assets.

## Build

Needs CMake, pkg-config and a C++17 compiler. CMake fetches
[ctrmml](https://github.com/ulalume/ctrmml), [ymfm](https://github.com/aaronsgiles/ymfm)
and [miniaudio](https://github.com/mackron/miniaudio).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build

# wasm
emcmake cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release
cmake --build build-wasm
ctest --test-dir build-wasm
```

`UPDATE=1 ctest ...` writes the expected output of the `cli` and `player` tests.

The wasm build makes `ctrmml_cmd.js`/`ctrmml_cmd.wasm` and two modules without
JavaScript, for an AudioWorklet:

- `ctrmml_player.wasm` (target `ctrmml-player`): the song player and preview synth, playing songs from `ctrmml_cmd_wasm_pack_song()`.
- `ctrmml_preview.wasm` (target `ctrmml-preview`): the preview synth, without GPL code. It has the exports of `ctrmml_player.wasm`, but refuses songs: `player_load()` and `player_relink()` return 1.

## External

This project is used here:

- https://github.com/ulalume/zed-ctrmml
- https://github.com/ulalume/language-server-ctrmml

## License

GPL v2. The files in `src/preview` are under the [MIT License](src/preview/LICENSE).

Third party licenses: [licenses/THIRD_PARTY_NOTICES.md](licenses/THIRD_PARTY_NOTICES.md)

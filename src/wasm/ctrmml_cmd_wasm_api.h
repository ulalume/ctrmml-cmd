#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

	// Compilation
	int ctrmml_cmd_wasm_compile(const char *text, const char *base_dir);
	const char *ctrmml_cmd_wasm_get_compile_error();
	const char *ctrmml_cmd_wasm_check_json(const char *text, const char *base_dir);

	// The compiled song as the player module loads it: serialize_song() with
	// source locations. The bytes come from malloc(); free() them once copied.
	// Null on failure, with the reason in ctrmml_cmd_wasm_get_last_error().
	uint8_t *ctrmml_cmd_wasm_pack_song(uint32_t *size);

	// Highlights
	uint32_t ctrmml_cmd_wasm_get_highlights(uint32_t ticks,
																					uint32_t *lines,
																					uint32_t *cols,
																					uint32_t max_entries);
	int32_t ctrmml_cmd_wasm_find_cursor_tick(uint32_t line, uint32_t col);

	// Export (writes to MEMFS paths, JS reads via FS.readFile)
	// The chip of WAV exports: 0 = YM2612 ladder DAC (default), 1 = clean YM3438 DAC.
	void ctrmml_cmd_wasm_set_ym2612_chip_type(int chip_type);
	int ctrmml_cmd_wasm_export_vgm(const char *text,
																 const char *base_dir,
																 const char *out_path);
	// Of the last VGM export: the samples at 44100 Hz from the loop point until
	// every channel has looped (0 without a loop), and whether the loops of all
	// channels line up at the end of the loop.
	const uint32_t *ctrmml_cmd_wasm_get_vgm_loop();
	int ctrmml_cmd_wasm_export_wav(const char *text,
																 const char *base_dir,
																 const char *out_path);
	int ctrmml_cmd_wasm_quickrom(const char **input_paths,
															 int count,
															 const char *out_path);
	int ctrmml_cmd_wasm_mdslink(const char **input_paths,
															int count,
															const char *seq_out,
															const char *pcm_out,
															const char *c_header_out,
															const char *asm_header_out);
	const char *ctrmml_cmd_wasm_get_last_error();
	const char *ctrmml_cmd_wasm_get_quickrom_info();
	const char *ctrmml_cmd_wasm_get_mdslink_info();

	// The compiled song for visualization, as numbers: its ppqn (0 without a
	// song) and the number of tracks, then for each track
	//   id, length, loop start, loop length, number of events
	// and for each of its events
	//   tick, note, on time, volume, transpose, instrument, line, col
	// The line and column are 0-based and those of its note or macro call in the
	// track itself, or -1. The array is valid until the next call.
	const int32_t *ctrmml_cmd_wasm_get_track_data();

	// Cursor channel info (JSON) — instrument data at cursor position
	const char *ctrmml_cmd_wasm_find_cursor_channel_json(uint32_t line, uint32_t col);

	// Instrument data lookup by ID
	const char *ctrmml_cmd_wasm_get_instrument_data_json(uint16_t ins_id);

#ifdef __cplusplus
}
#endif

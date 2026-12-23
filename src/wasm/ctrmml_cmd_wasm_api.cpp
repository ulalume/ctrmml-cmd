#include "wasm/ctrmml_cmd_wasm_api.h"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <vector>

#include "check/check.h"
#include "common/exception_text.h"
#include "common/json_writer.h"
#include "export/mdslink_tool.h"
#include "export/rom_builder.h"
#include "export/song_export.h"
#include "platform/mdsdrv.h"
#include "song/cursor_instrument.h"
#include "song/highlight_tracker.h"
#include "song/mml_compile.h"
#include "song_blob.h"

namespace
{
	Ym2612ChipType g_ym2612_chip_type = Ym2612ChipType::Ym2612;

	CompiledSong g_compiled;
	// The instruments of g_compiled, read by the first query for them.
	std::unique_ptr<MDSDRV_Data> g_instruments;

	std::string g_last_error;
	std::string g_quickrom_info;
	std::string g_mdslink_info;

	// Returned text lives until the next call that returns JSON.
	const char *return_json(std::string json)
	{
		static std::string returned;
		returned = std::move(json);
		return returned.c_str();
	}

	// Runs a request. Returns 0, or 1 with its exception in g_last_error.
	template <typename Request>
	int run(Request request)
	{
		g_last_error.clear();
		try
		{
			request();
			return 0;
		}
		catch (...)
		{
			g_last_error = current_exception_text();
			return 1;
		}
	}

	template <typename... Pointers>
	void require(Pointers... pointers)
	{
		if (!(pointers && ...))
			throw std::invalid_argument("invalid input");
	}

	// Text from the editor, with its samples in `base_dir`.
	MmlSource editor_text(const char *text, const char *base_dir)
	{
		require(text, base_dir);
		return {text, base_dir, "input.mml"};
	}

	std::vector<std::string> input_files(const char **paths, int count)
	{
		require(paths, count > 0);
		if (std::find(paths, paths + count, nullptr) != paths + count)
			throw std::invalid_argument("null input path");
		return {paths, paths + count};
	}

	// Null if there is no song or its instruments have an error.
	const MDSDRV_Data *instruments()
	{
		if (!g_instruments && g_compiled.song)
		{
			auto data = std::make_unique<MDSDRV_Data>();
			try
			{
				data->read_song(*g_compiled.song);
				g_instruments = std::move(data);
			}
			catch (std::exception &)
			{
			}
		}
		return g_instruments.get();
	}

	void write_instrument(JsonWriter &json, const InstrumentData &instrument)
	{
		const char *type = instrument.type == MDSDRV_Data::INS_FM ? "fm"
				: instrument.type == MDSDRV_Data::INS_PSG ? "psg"
				: instrument.type == MDSDRV_Data::INS_PCM ? "pcm"
				: "unknown";
		json.field("instrument_type", type);
		if (instrument.bytes.empty())
			return;
		json.begin_array("data");
		for (uint8_t byte : instrument.bytes)
			json.value(byte);
		json.end_array();
	}
}

extern "C" int ctrmml_cmd_wasm_compile(const char *text, const char *base_dir)
{
	return run([&] {
		const MmlSource source = editor_text(text, base_dir);
		g_compiled = {};
		g_instruments.reset();
		g_compiled = compile_mml(source);
	});
}

extern "C" const char *ctrmml_cmd_wasm_get_compile_error()
{
	return g_last_error.c_str();
}

extern "C" const char *ctrmml_cmd_wasm_check_json(const char *text, const char *base_dir)
{
	const auto report = ctrmml_cmd::check(editor_text(text, base_dir), "input.mml", &g_compiled);
	g_instruments.reset();
	return return_json(ctrmml_cmd::check_report_json(report));
}

extern "C" uint8_t *ctrmml_cmd_wasm_pack_song(uint32_t *size)
{
	uint8_t *bytes = nullptr;
	run([&] {
		require(size);
		*size = 0;
		if (!g_compiled.song)
			throw std::runtime_error("no compiled song");
		const std::vector<uint8_t> packed = serialize_song(*g_compiled.song, true);
		bytes = static_cast<uint8_t *>(std::malloc(packed.size()));
		if (!bytes)
			throw std::bad_alloc();
		std::copy(packed.begin(), packed.end(), bytes);
		*size = static_cast<uint32_t>(packed.size());
	});
	return bytes;
}

extern "C" uint32_t ctrmml_cmd_wasm_get_highlights(
		uint32_t ticks, uint32_t *lines, uint32_t *cols, uint32_t max_entries)
{
	const auto positions = collect_highlights(g_compiled.tracks, ticks, max_entries);
	for (size_t i = 0; i < positions.size(); ++i)
	{
		lines[i] = positions[i].line;
		cols[i] = positions[i].col;
	}
	return static_cast<uint32_t>(positions.size());
}

extern "C" int32_t ctrmml_cmd_wasm_find_cursor_tick(uint32_t line, uint32_t col)
{
	if (!g_compiled.song)
		return -1;
	return static_cast<int32_t>(find_cursor_tick(*g_compiled.song, g_compiled.lines, line, col));
}

extern "C" void ctrmml_cmd_wasm_set_ym2612_chip_type(int chip_type)
{
	g_ym2612_chip_type = ym2612_chip_type(chip_type);
}

extern "C" int ctrmml_cmd_wasm_export_vgm(const char *text, const char *base_dir, const char *out_path)
{
	return run([&] {
		require(out_path);
		export_vgm(editor_text(text, base_dir), out_path);
	});
}

extern "C" int ctrmml_cmd_wasm_export_wav(const char *text, const char *base_dir, const char *out_path)
{
	return run([&] {
		require(out_path);
		export_wav(editor_text(text, base_dir), out_path, g_ym2612_chip_type);
	});
}

extern "C" int ctrmml_cmd_wasm_quickrom(const char **input_paths, int count, const char *out_path)
{
	return run([&] {
		require(out_path);
		g_quickrom_info = format_rom_summary(build_rom(input_files(input_paths, count), out_path));
	});
}

extern "C" int ctrmml_cmd_wasm_mdslink(const char **input_paths, int count, const char *seq_out,
		const char *pcm_out, const char *c_header_out, const char *asm_header_out)
{
	return run([&] {
		require(seq_out, pcm_out, c_header_out, asm_header_out);
		const MdslinkOutput output = link_songs(input_files(input_paths, count));
		write_mdslink_output(output, {seq_out, pcm_out, asm_header_out, c_header_out});
		g_mdslink_info = format_mdslink_summary(output);
	});
}

extern "C" const char *ctrmml_cmd_wasm_get_quickrom_info()
{
	return g_quickrom_info.c_str();
}

extern "C" const char *ctrmml_cmd_wasm_get_mdslink_info()
{
	return g_mdslink_info.c_str();
}

extern "C" const char *ctrmml_cmd_wasm_get_last_error()
{
	return g_last_error.c_str();
}

extern "C" const char *ctrmml_cmd_wasm_get_track_data_json()
{
	JsonWriter json;
	json.begin_object().field("ppqn", g_compiled.song ? g_compiled.song->get_ppqn() : 0).begin_array("tracks");
	for (const auto &[track_id, info] : g_compiled.tracks)
	{
		json.begin_object()
				.field("id", track_id)
				.field("length", info.length)
				.field("loop_start", info.loop_start)
				.field("loop_length", info.loop_length)
				.begin_array("events");
		for (const auto &[tick, event] : info.events)
		{
			json.begin_object();
			if (event.position)
				json.field("line", event.position->get_line()).field("col", event.position->get_column());
			json.field("tick", tick)
					.field("note", event.note)
					.field("on_time", event.on_time)
					.field("off_time", event.off_time)
					.field("instrument", event.instrument)
					.field("volume", event.volume)
					.field("transpose", event.transpose)
					.field("is_tie", event.is_tie)
					.field("is_slur", event.is_slur)
					.field("coarse_volume", event.coarse_volume_flag)
					.field("pitch_envelope", event.pitch_envelope)
					.field("portamento", event.portamento)
					.end_object();
		}
		json.end_array().end_object();
	}
	return return_json(json.end_array().end_object().str());
}

extern "C" const char *ctrmml_cmd_wasm_find_cursor_channel_json(uint32_t line, uint32_t col)
{
	const MDSDRV_Data *data = instruments();
	const auto cursor = data
			? find_cursor_instrument(*g_compiled.song, g_compiled.lines, *data, line, col)
			: std::nullopt;
	if (!cursor)
		return return_json("null");

	JsonWriter json;
	json.begin_object().field("track_id", cursor->track_id).field("instrument_id", cursor->instrument_id);
	write_instrument(json, cursor->instrument);
	if (cursor->fm3_flags)
		json.field("fm3_flags", *cursor->fm3_flags);
	return return_json(json.end_object().str());
}

extern "C" const char *ctrmml_cmd_wasm_get_instrument_data_json(uint16_t ins_id)
{
	const MDSDRV_Data *data = instruments();
	const auto instrument = data ? find_instrument(*data, ins_id) : std::nullopt;
	if (!instrument)
		return return_json("null");
	JsonWriter json;
	json.begin_object();
	write_instrument(json, *instrument);
	return return_json(json.end_object().str());
}

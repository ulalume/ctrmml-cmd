// Runs a script on the exports of the player module, built natively.
// player_script.mjs runs the same on the WebAssembly module.
//
//   player-script <script>
//
// A line is the name of an export with its numbers, or one of:
//   song <file.mml>             the song for player_load and player_relink
//   bytes <hex>                 other data in the place of the song
//   player_load <tick>          prints the result
//   player_relink               prints the result
//   preview_load_fm <hex>, preview_load_psg <hex>
//   render <frames> <count>     renders `count` blocks and prints a hash of the samples, playing
//                               state and ticks of each, then the state and ticks at the end
// Results end with the text of the last error. Paths start at the script.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "preview/player_exports.cpp"
#include "song/mml_compile.h"
#include "song_blob.h"

namespace
{
	using Number = uint32_t;

	std::vector<uint8_t> g_song;

	std::vector<uint8_t> hex_bytes(const std::string &hex)
	{
		std::vector<uint8_t> bytes;
		for (size_t i = 0; i + 1 < hex.size(); i += 2)
			bytes.push_back(static_cast<uint8_t>(std::stoul(hex.substr(i, 2), nullptr, 16)));
		return bytes;
	}

	uint32_t to_inbox(const std::vector<uint8_t> &bytes)
	{
		std::copy(bytes.begin(), bytes.end(), player_inbox(static_cast<uint32_t>(bytes.size())));
		return static_cast<uint32_t>(bytes.size());
	}

	void render(uint32_t frames, uint32_t count)
	{
		uint32_t hash = 2166136261u;
		auto add = [&hash](uint32_t word) { hash = (hash ^ word) * 16777619u; };
		for (; count > 0; --count)
		{
			const float *samples = player_render(frames);
			for (uint32_t i = 0; i < frames * 2; ++i)
			{
				uint32_t word;
				std::memcpy(&word, &samples[i], sizeof(word));
				add(word);
			}
			add(player_is_playing());
			add(player_ticks());
		}
		std::printf(": %08x playing %d ticks %u %s", hash, player_is_playing(), player_ticks(), player_last_error());
	}

	const std::map<std::string, std::function<void(Number, Number)>> kExports = {
			{"player_init", [](Number rate, Number) { player_init(rate); }},
			{"player_stop", [](Number, Number) { player_stop(); }},
			{"player_set_mute_mask", [](Number chip, Number mask) { player_set_mute_mask(chip, mask); }},
			{"player_set_ym2612_chip_type", [](Number type, Number) { player_set_ym2612_chip_type(type); }},
			{"player_set_stop_at_pcm_end", [](Number enabled, Number) { player_set_stop_at_pcm_end(enabled); }},
			{"preview_init", [](Number rate, Number) { preview_init(rate); }},
			{"preview_deinit", [](Number, Number) { preview_deinit(); }},
			{"preview_set_mode", [](Number mode, Number) { preview_set_mode(mode); }},
			{"preview_set_mono", [](Number mono, Number) { preview_set_mono(mono); }},
			{"preview_set_fm_op_mask", [](Number mask, Number) { preview_set_fm_op_mask(mask); }},
			{"preview_note_on", [](Number note, Number velocity) { preview_note_on(note, velocity); }},
			{"preview_note_on_attenuation", [](Number note, Number tl) { preview_note_on_attenuation(note, tl); }},
			{"preview_note_off", [](Number note, Number) { preview_note_off(note); }},
			{"preview_all_notes_off", [](Number, Number) { preview_all_notes_off(); }},
	};

	void run(const std::string &line, const std::filesystem::path &dir)
	{
		std::istringstream args(line);
		std::string command, text;
		std::getline(args, command, ' ');
		std::getline(args, text);
		args = std::istringstream(text);
		Number a = 0, b = 0;
		args >> a >> b;

		std::printf("%s", line.c_str());
		if (command == "song")
			g_song = serialize_song(*compile_mml(mml_file((dir / text).string())).song, true);
		else if (command == "bytes")
			g_song = hex_bytes(text);
		else if (command == "preview_load_fm" || command == "preview_load_psg")
		{
			const uint32_t size = to_inbox(hex_bytes(text));
			(command == "preview_load_fm" ? preview_load_fm : preview_load_psg)(player_inbox(size), size);
		}
		else if (command == "player_load" || command == "player_relink")
		{
			const uint32_t size = to_inbox(g_song);
			const int result = command == "player_load" ? player_load(size, a) : player_relink(size);
			std::printf(": %d %s", result, player_last_error());
		}
		else if (command == "render")
			render(a, b);
		else
			kExports.at(command)(a, b);
		std::printf("\n");
	}
}

int main(int argc, char **argv)
{
	std::ifstream script(argc == 2 ? argv[1] : "");
	if (!script)
	{
		std::cerr << "usage: player-script <script>\n";
		return 2;
	}
	std::string line;
	while (std::getline(script, line))
	{
		if (!line.empty() && line[0] != '#')
			run(line, std::filesystem::path(argv[1]).parent_path());
	}
	return 0;
}

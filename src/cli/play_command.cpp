#include "cli/play_command.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include "audio/vgm_audio_renderer.h"
#include "cli/audio_output.h"
#include "cli/play_frames.h"
#include "common/exception_text.h"
#include "common/json_writer.h"
#include "song/highlight_tracker.h"
#include "song/mml_compile.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <signal.h>
#include <unistd.h>
#endif

namespace
{
	constexpr uint32_t kSampleRate = 44100;
	constexpr uint32_t kMaxHighlights = 64;

	std::atomic<bool> g_stop_requested(false);

	std::filesystem::path pid_path()
	{
		return std::filesystem::temp_directory_path() / "ctrmml-cmd.pid";
	}

	void write_pid()
	{
#if defined(_WIN32)
		const auto pid = GetCurrentProcessId();
#else
		const auto pid = getpid();
#endif
		std::ofstream(pid_path()) << pid;
	}

	bool stop_process(long long pid)
	{
#if defined(_WIN32)
		HANDLE process = OpenProcess(PROCESS_TERMINATE, FALSE, static_cast<DWORD>(pid));
		if (!process)
			return false;
		const BOOL ok = TerminateProcess(process, 0);
		CloseHandle(process);
		return ok != 0;
#else
		return kill(static_cast<pid_t>(pid), SIGTERM) == 0;
#endif
	}

	void stop_on_signals()
	{
#if !defined(_WIN32)
		for (int number : {SIGINT, SIGTERM})
			signal(number, [](int) { g_stop_requested.store(true); });
#endif
	}

	std::mutex g_changes_mutex;
	PlayChanges g_changes;

	void start_frame_reader()
	{
		std::thread([] {
			while (auto frame = read_play_frame(std::cin))
			{
				std::lock_guard<std::mutex> lock(g_changes_mutex);
				g_changes.add(std::move(*frame));
			}
		}).detach();
	}

	PlayChanges take_changes()
	{
		std::lock_guard<std::mutex> lock(g_changes_mutex);
		return std::exchange(g_changes, {});
	}

	void set_mute_masks(VgmAudioRenderer &renderer, const std::map<int, uint32_t> &masks)
	{
		for (const auto &[chip_id, mask] : masks)
			renderer.set_mute_mask(chip_id, mask);
	}

	// An error leaves the previous version playing.
	void hot_reload_song(const MmlSource &source, CompiledSong &playing, VgmAudioRenderer &renderer,
			AudioOutput &output)
	{
		const char *failed = "hot-reload: compile failed: ";
		try
		{
			CompiledSong fresh = compile_mml(source);
			failed = "hot-reload: relink failed: ";
			const auto lock = output.lock_renderer();
			renderer.relink_song(fresh.song);
			playing = std::move(fresh);
		}
		catch (...)
		{
			std::cerr << failed << current_exception_text() << "\n";
		}
	}

	void print_highlight(uint32_t ticks, const CompiledSong &song)
	{
		JsonWriter json;
		json.begin_object().field("type", "highlight").field("ticks", ticks).begin_array("positions");
		for (const auto &position : collect_highlights(song.tracks, ticks, kMaxHighlights))
			json.begin_object().field("line", position.line).field("col", position.col).end_object();
		std::cout << json.end_array().end_object().str() << std::endl;
	}

	// `position` is `line:col`, both from 1.
	uint32_t start_tick(const CompiledSong &song, const std::string &position)
	{
		const size_t colon = position.find(':');
		uint32_t line = 0;
		uint32_t col = 0;
		if (colon == std::string::npos || !parse_uint(position.substr(0, colon), line)
				|| !parse_uint(position.substr(colon + 1), col))
			return 0;
		return find_cursor_tick(*song.song, song.lines, line > 0 ? line - 1 : 0, col > 0 ? col - 1 : 0);
	}
}

int run_play(const CliArgs &args)
{
	CliInput input = CliInput::from_first_argument(args.front());
	std::string start;
	bool follow = false;
	bool hot_reload = false;
	Ym2612ChipType chip_type = Ym2612ChipType::Ym2612;
	parse_options({args.begin() + 1, args.end()}, {
			text_option({"--start"}, start),
			text_option({"--path"}, input.display_path),
			flag_option({"--follow"}, follow),
			flag_option({"--hot-reload"}, hot_reload),
			chip_type_option(chip_type),
	});
	if (hot_reload && !input.from_stdin)
		throw std::runtime_error("ctrmml-cmd play: --hot-reload requires --stdin");

	CompiledSong song;
	PlayChanges initial;
	if (hot_reload)
	{
		while (!initial.text)
		{
			auto frame = read_play_frame(std::cin);
			if (!frame)
				throw std::runtime_error("ctrmml-cmd play: hot-reload expected initial UPDATE frame");
			initial.add(std::move(*frame));
		}
		song = compile_mml(input.stdin_source(*initial.text));
	}
	else
	{
		song = compile_mml(input.read());
	}

	VgmAudioRenderer renderer(song.song, kSampleRate, start_tick(song, start));
	renderer.set_ym2612_chip_type(chip_type);
	set_mute_masks(renderer, initial.mute_masks);

	stop_on_signals();
	{
		AudioOutput output(renderer, kSampleRate);
		write_pid();
		if (hot_reload)
			start_frame_reader();

		std::optional<uint32_t> last_ticks;
		while (!g_stop_requested.load())
		{
			const PlayChanges changes = take_changes();
			if (!changes.mute_masks.empty())
			{
				const auto lock = output.lock_renderer();
				set_mute_masks(renderer, changes.mute_masks);
			}
			if (changes.text)
				hot_reload_song(input.stdin_source(*changes.text), song, renderer, output);

			uint32_t ticks = 0;
			{
				const auto lock = output.lock_renderer();
				if (renderer.is_finished())
					break;
				ticks = renderer.ticks();
			}
			if (follow && ticks != last_ticks)
			{
				last_ticks = ticks;
				print_highlight(ticks, song);
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
	}

	if (!renderer.last_error().empty())
	{
		std::cout << "Playback error: " << renderer.last_error() << std::endl;
		if (follow)
		{
			JsonWriter json;
			json.begin_object().field("type", "playback_error").field("message", renderer.last_error()).end_object();
			std::cout << json.str() << std::endl;
		}
	}
	std::error_code ignored;
	std::filesystem::remove(pid_path(), ignored);
	// The reader may be blocked in a read that nothing but the end of the
	// process interrupts, holding the lock of stdin.
	std::cout.flush();
	if (hot_reload)
		std::_Exit(0);
	return 0;
}

int run_stop(const CliArgs &)
{
	long long pid = 0;
	std::ifstream(pid_path()) >> pid;
	if (!pid || !stop_process(pid))
		throw std::runtime_error("no running process");
	return 0;
}

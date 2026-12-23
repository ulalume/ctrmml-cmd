#include "play_command.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include "audio_output.h"
#include "exception_text.h"
#include "highlight_tracker.h"
#include "json_writer.h"
#include "mml_compile.h"
#include "vgm_audio_renderer.h"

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

	// With --hot-reload, stdin carries versions of the song in frames of
	// `UPDATE <bytes>\n`, that many bytes of MML and an optional `\n`. `END\n`
	// or the end of the input ends them.
	std::optional<std::string> read_update(std::istream &in)
	{
		const std::string prefix = "UPDATE ";
		std::string header;
		if (!std::getline(in, header))
			return std::nullopt;
		if (!header.empty() && header.back() == '\r')
			header.pop_back();
		if (header == "END")
			return std::nullopt;
		if (header.rfind(prefix, 0) != 0)
		{
			std::cerr << "hot-reload: expected `UPDATE <bytes>`, got `" << header << "`\n";
			return std::nullopt;
		}
		uint32_t size = 0;
		if (!parse_uint(header.substr(prefix.size()), size))
		{
			std::cerr << "hot-reload: bad byte count in `" << header << "`\n";
			return std::nullopt;
		}
		std::string text(size, '\0');
		if (!in.read(text.data(), static_cast<std::streamsize>(size)))
		{
			std::cerr << "hot-reload: stdin closed mid-frame (expected " << size
								<< " bytes, got " << in.gcount() << ")\n";
			return std::nullopt;
		}
		if (in.peek() == '\n')
			in.get();
		return text;
	}

	std::mutex g_update_mutex;
	std::optional<std::string> g_update;

	void start_update_reader()
	{
		std::thread([] {
			while (auto update = read_update(std::cin))
			{
				std::lock_guard<std::mutex> lock(g_update_mutex);
				g_update = std::move(update);
			}
		}).detach();
	}

	std::optional<std::string> take_update()
	{
		std::lock_guard<std::mutex> lock(g_update_mutex);
		return std::exchange(g_update, std::nullopt);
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
			renderer.relink_song(fresh.song, renderer.get_driver()->get_player_ticks());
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
		return static_cast<uint32_t>(find_cursor_tick(*song.song, song.lines,
				line > 0 ? line - 1 : 0, col > 0 ? col - 1 : 0));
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
	if (hot_reload)
	{
		const auto text = read_update(std::cin);
		if (!text)
			throw std::runtime_error("ctrmml-cmd play: hot-reload expected initial UPDATE frame");
		song = compile_mml(input.stdin_source(*text));
	}
	else
	{
		song = compile_mml(input.read());
	}

	VgmAudioRenderer renderer(song.song, start_tick(song, start));
	renderer.set_ym2612_chip_type(chip_type);
	renderer.setup_stream(kSampleRate);

	stop_on_signals();
	AudioOutput output;
	if (!output.start(&renderer, kSampleRate))
		throw std::runtime_error("audio output failed");
	write_pid();
	if (hot_reload)
		start_update_reader();

	std::optional<uint32_t> last_ticks;
	while (!g_stop_requested.load())
	{
		if (const auto text = take_update())
			hot_reload_song(input.stdin_source(*text), song, renderer, output);

		uint32_t ticks = 0;
		{
			const auto lock = output.lock_renderer();
			if (renderer.is_finished())
				break;
			ticks = renderer.get_driver()->get_player_ticks();
		}
		if (follow && ticks != last_ticks)
		{
			last_ticks = ticks;
			print_highlight(ticks, song);
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}

	output.stop();
	if (follow && !renderer.last_error().empty())
	{
		JsonWriter json;
		json.begin_object().field("type", "playback_error").field("message", renderer.last_error()).end_object();
		std::cout << json.str() << std::endl;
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

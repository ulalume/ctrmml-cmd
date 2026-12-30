#include <algorithm>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

#include "check/check.h"
#include "cli/cli_options.h"
#include "cli/play_command.h"
#include "common/exception_text.h"
#include "common/json_writer.h"
#include "export/mdslink_tool.h"
#include "export/rom_builder.h"
#include "export/song_export.h"
#include "song/highlight_tracker.h"
#include "song/mml_compile.h"
#include "song/track_data.h"

namespace
{
	// Options of the commands that take a file in any place.
	CliInput parse_input(const CliArgs &args, std::vector<CliOption> options)
	{
		CliInput input;
		options.push_back(flag_option({"--stdin", "-"}, input.from_stdin));
		options.push_back(text_option({"--path"}, input.display_path));
		const CliArgs rest = parse_options(args, options);
		if (!rest.empty())
			input.file = rest.front();
		return input;
	}

	int run_check(const CliArgs &args)
	{
		bool json = false;
		const CliInput input = parse_input(args, {flag_option({"--json"}, json)});
		if (!input.from_stdin && input.file.empty())
			throw UsageError();
		const MmlSource source = input.read();
		const std::string path = input.from_stdin ? source.name : std::filesystem::absolute(input.file).string();
		const auto report = ctrmml_cmd::check(source, path);
		if (json)
			std::cout << ctrmml_cmd::check_report_json(report) << std::endl;
		else if (!report.ok())
			std::cerr << ctrmml_cmd::format_message(report.errors.front()) << std::endl;
		return report.ok() ? 0 : 1;
	}

	CliOption uint_option(const std::string &name, uint32_t &out)
	{
		return {{name}, 1, [&out](const std::string *values) {
			if (!parse_uint(values[0], out))
				throw UsageError();
		}};
	}

	// Prints what `write` makes of the compiled song, or an object with the
	// error.
	int print_song_json(const CliInput &input, const std::function<std::string(const CompiledSong &)> &write)
	{
		try
		{
			if (!input.from_stdin && input.file.empty())
				throw std::runtime_error("no input file");
			std::cout << write(compile_mml(input.read())) << std::endl;
			return 0;
		}
		catch (std::exception &e)
		{
			std::cout << JsonWriter().begin_object().field("error", e.what()).end_object().str() << std::endl;
			return 1;
		}
	}

	// The line and the column are 0-based, as in ctrmml_cmd_wasm_find_cursor_tick().
	int run_find_cursor_tick(const CliArgs &args)
	{
		uint32_t line = 0;
		uint32_t col = 0;
		const CliInput input = parse_input(args, {uint_option("--line", line), uint_option("--col", col)});
		return print_song_json(input, [&](const CompiledSong &compiled) {
			return JsonWriter().begin_object()
					.field("cursor_tick", find_cursor_tick(*compiled.song, compiled.lines, line, col))
					.field("ppqn", compiled.song->get_ppqn())
					.end_object().str();
		});
	}

	int run_tracks(const CliArgs &args)
	{
		return print_song_json(parse_input(args, {}), track_data_json);
	}

	int run_mdslink(const CliArgs &args)
	{
		MdslinkPaths paths;
		const CliArgs inputs = parse_options(args, {
				{{"-o", "--output"}, 2, [&](const std::string *values) {
					paths.seq = values[0];
					paths.pcm = values[1];
				}},
				text_option({"-h", "--c-header"}, paths.c_header),
				text_option({"-i", "--asm-header"}, paths.asm_header),
		});
		write_mdslink_output(link_songs(inputs), paths);
		return 0;
	}

	int run_quickrom(const CliArgs &args)
	{
		std::string out_path;
		const CliArgs inputs = parse_options(args, {text_option({"--out"}, out_path)});
		for (const std::string &input : inputs)
		{
			if (!input.empty() && input[0] == '-')
				throw std::runtime_error("unknown option: " + input);
		}
		if (inputs.empty())
			throw UsageError();
		if (out_path.empty())
		{
			const std::string stem = std::filesystem::path(inputs.front()).stem().string();
			out_path = (std::filesystem::current_path() / ((stem.empty() ? "song" : stem) + ".bin")).string();
		}
		const RomSummary summary = build_rom(inputs, out_path);
		std::cout << "wrote " << out_path << "\n" << format_rom_summary(summary) << "\n";
		return 0;
	}

	int run_export(const CliArgs &args)
	{
		CliInput input = CliInput::from_first_argument(args.front());
		std::string out_path;
		bool wav = false;
		bool vgm = false; // the default
		Ym2612ChipType chip_type = Ym2612ChipType::Ym2612;
		parse_options({args.begin() + 1, args.end()}, {
				flag_option({"--vgm"}, vgm),
				flag_option({"--wav"}, wav),
				text_option({"--out"}, out_path),
				text_option({"--path"}, input.display_path),
				chip_type_option(chip_type),
		});
		if (out_path.empty())
		{
			std::filesystem::path path = input.from_stdin && !input.display_path.empty()
					? std::filesystem::absolute(input.display_path)
					: std::filesystem::path(input.file);
			out_path = path.replace_extension(wav ? ".wav" : ".vgm").string();
		}
		if (wav)
			export_wav(input.read(), out_path, chip_type);
		else
			export_vgm(input.read(), out_path);
		return 0;
	}

	struct Command
	{
		std::string name;
		std::vector<const char *> usage;
		int (*run)(const CliArgs &args);
	};

	const std::vector<Command> kCommands = {
			{"play",
					{"<file> [--start line:col] [--follow] [--chip-type ym2612|ym3438]",
							"--stdin --path <path> [--follow] [--hot-reload]"},
					run_play},
			{"stop", {""}, run_stop},
			{"check", {"[--json] <file>"}, run_check},
			{"find-cursor-tick", {"[--stdin --path <path>] [--line N --col M] <file>"}, run_find_cursor_tick},
			{"tracks", {"[--stdin --path <path>] <file>"}, run_tracks},
			{"mdslink", {"[options] <input files...>"}, run_mdslink},
			{"quickrom", {"[--out rom.bin] <input files...>"}, run_quickrom},
			{"export", {"<file> --vgm|--wav [--out path] [--chip-type ym2612|ym3438]"}, run_export},
	};

	void print_usage()
	{
		std::cerr << "Usage:\n";
		for (const Command &command : kCommands)
		{
			for (const std::string usage : command.usage)
				std::cerr << "  ctrmml-cmd " << command.name << (usage.empty() ? "" : " ") << usage << "\n";
		}
	}
}

int main(int argc, char **argv)
{
	const CliArgs args(argv + std::min(argc, 2), argv + argc);
	try
	{
		for (const Command &command : kCommands)
		{
			if (argc > 1 && command.name == argv[1] && (!args.empty() || command.run == run_stop))
				return command.run(args);
		}
		print_usage();
	}
	catch (UsageError &)
	{
		print_usage();
	}
	catch (...)
	{
		std::cerr << current_exception_text() << std::endl;
	}
	return 1;
}

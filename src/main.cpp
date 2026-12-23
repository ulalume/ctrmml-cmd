#include <algorithm>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "cli_options.h"
#include "ctrmml_cmd.h"
#include "exception_text.h"
#include "highlight_tracker.h"
#include "json_writer.h"
#include "mdslink_tool.h"
#include "mml_compile.h"
#include "play_command.h"
#include "rom_builder.h"
#include "song_export.h"
#include "template_rom_data.h"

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

	// The line and the column are 0-based, as in ctrmml_cmd_wasm_find_cursor_tick().
	int run_find_cursor_tick(const CliArgs &args)
	{
		uint32_t line = 0;
		uint32_t col = 0;
		const CliInput input = parse_input(args, {uint_option("--line", line), uint_option("--col", col)});
		JsonWriter json;
		int exit_code = 0;
		try
		{
			if (!input.from_stdin && input.file.empty())
				throw std::runtime_error("no input file");
			const CompiledSong compiled = compile_mml(input.read());
			json.begin_object()
					.field("cursor_tick", find_cursor_tick(*compiled.song, compiled.lines, line, col))
					.field("ppqn", compiled.song->get_ppqn());
		}
		catch (std::exception &e)
		{
			json.begin_object().field("error", e.what());
			exit_code = 1;
		}
		std::cout << json.end_object().str() << std::endl;
		return exit_code;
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
		RomBuildOptions options;
		options.inputs = parse_options(args, {text_option({"--out"}, options.output_rom_path)});
		for (const std::string &input : options.inputs)
		{
			if (!input.empty() && input[0] == '-')
				throw std::runtime_error("unknown option: " + input);
		}
		if (options.inputs.empty())
			throw UsageError();
		if (options.output_rom_path.empty())
		{
			const std::string stem = std::filesystem::path(options.inputs.front()).stem().string();
			options.output_rom_path =
					(std::filesystem::current_path() / ((stem.empty() ? "song" : stem) + ".bin")).string();
		}
		options.template_rom_bytes.assign(
				ctrmml_embedded::kTemplateRomData,
				ctrmml_embedded::kTemplateRomData + ctrmml_embedded::kTemplateRomSize);

		const auto result = run_rom_build(options);
		if (!result.ok)
			throw std::runtime_error(result.error);
		std::cout << "wrote " << options.output_rom_path << "\n"
							<< format_rom_build_summary(result, std::filesystem::file_size(options.output_rom_path)) << "\n";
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

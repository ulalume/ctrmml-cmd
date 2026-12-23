#include "cli/cli_options.h"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <utility>

CliOption flag_option(std::vector<std::string> names, bool &out)
{
	return {std::move(names), 0, [&out](const std::string *) { out = true; }};
}

CliOption text_option(std::vector<std::string> names, std::string &out)
{
	return {std::move(names), 1, [&out](const std::string *values) { out = values[0]; }};
}

CliOption chip_type_option(Ym2612ChipType &out)
{
	return {{"--chip-type"}, 1, [&out](const std::string *values) {
		if (values[0] == "ym2612")
			out = Ym2612ChipType::Ym2612;
		else if (values[0] == "ym3438")
			out = Ym2612ChipType::Ym3438;
		else
			throw std::runtime_error("invalid chip type (expected ym2612 or ym3438)");
	}};
}

CliArgs parse_options(const CliArgs &args, const std::vector<CliOption> &options)
{
	CliArgs rest;
	for (size_t i = 0; i < args.size(); ++i)
	{
		const auto option = std::find_if(options.begin(), options.end(), [&](const CliOption &candidate) {
			return std::count(candidate.names.begin(), candidate.names.end(), args[i]) != 0
					&& i + candidate.value_count < args.size();
		});
		if (option == options.end())
		{
			rest.push_back(args[i]);
			continue;
		}
		option->apply(args.data() + i + 1);
		i += option->value_count;
	}
	return rest;
}

bool parse_uint(const std::string &text, uint32_t &out)
{
	try
	{
		out = static_cast<uint32_t>(std::stoul(text));
		return true;
	}
	catch (std::logic_error &)
	{
		return false;
	}
}

CliInput CliInput::from_first_argument(const std::string &argument)
{
	CliInput input;
	input.from_stdin = argument == "--stdin" || argument == "-";
	input.file = argument;
	return input;
}

MmlSource CliInput::read() const
{
	if (!from_stdin)
		return mml_file(file);
	std::ostringstream text;
	text << std::cin.rdbuf();
	return stdin_source(text.str());
}

MmlSource CliInput::stdin_source(const std::string &text) const
{
	if (display_path.empty())
		return {text, std::filesystem::current_path().string(), "<stdin>"};
	const std::filesystem::path path = std::filesystem::absolute(display_path);
	return {text, path.parent_path().string(), path.string()};
}

#pragma once

#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#include "audio/ymfm_ym2612_device.h"
#include "song/mml_compile.h"

//! The arguments after the name of a command.
using CliArgs = std::vector<std::string>;

//! Arguments that a command cannot run with; main() prints the usage.
struct UsageError : std::runtime_error
{
	UsageError() : std::runtime_error("usage") {}
};

struct CliOption
{
	std::vector<std::string> names;
	size_t value_count;
	std::function<void(const std::string *values)> apply;
};

CliOption flag_option(std::vector<std::string> names, bool &out);
CliOption text_option(std::vector<std::string> names, std::string &out);
CliOption chip_type_option(Ym2612ChipType &out);

//! Applies `options` and returns the other arguments. An option without all
//! of its values counts as one of those.
CliArgs parse_options(const CliArgs &args, const std::vector<CliOption> &options);

//! Returns false if `text` does not start with a number.
bool parse_uint(const std::string &text, uint32_t &out);

//! The MML a command reads: a file, or stdin with the path it belongs to.
struct CliInput
{
	bool from_stdin = false;
	std::string file;
	std::string display_path;

	//! For a command whose first argument is a file, `--stdin` or `-`.
	static CliInput from_first_argument(const std::string &argument);

	//! Reads the file or all of stdin.
	MmlSource read() const;
	//! The source for `text` that was read from stdin.
	MmlSource stdin_source(const std::string &text) const;
};

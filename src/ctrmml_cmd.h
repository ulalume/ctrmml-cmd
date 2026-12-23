#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "mml_compile.h"

namespace ctrmml_cmd
{
struct CheckMessage
{
	std::string message;
	std::string path;
	uint32_t line = 0;
	uint32_t col = 0;
	uint32_t length = 0;
	std::string code;
	std::string raw;
};

	struct CheckReport
	{
		std::vector<CheckMessage> errors;
		std::vector<CheckMessage> warnings;

		bool ok() const { return errors.empty(); }
	};

	//! Compiles a source and collects its errors and warnings. `path` is what
	//! messages other than compile errors call it. `out_compiled` gets the song
	//! if it compiles.
	CheckReport check(const MmlSource &source, const std::string &path, CompiledSong *out_compiled = nullptr);
	std::string check_report_json(const CheckReport &report);
	//! Appends `value` to `out` as a quoted, escaped JSON string.
	void append_json_string(std::string &out, const std::string &value);

	//! A message as `path:line:col: message`, or as the compiler printed it.
	std::string format_message(const CheckMessage &message);
}

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "input.h"
#include "song/mml_compile.h"

namespace ctrmml_cmd
{
	//! Lines and columns count from 1; 0 stands for no position.
	struct CheckMessage
	{
		std::string message;
		std::string path;
		uint32_t line = 0;
		uint32_t col = 0;
		uint32_t length = 0;
		std::string code;
		std::string raw; //!< The text to print instead of format_message()'s own.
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

	//! A message as `path:line:col: message`, or as the compiler printed it.
	std::string format_message(const CheckMessage &message);

	//! A message about one character of the source.
	CheckMessage message_at(const std::shared_ptr<InputRef> &position, const std::string &path,
			const std::string &text, const std::string &code);
}

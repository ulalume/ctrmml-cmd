#include "check.h"

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <sstream>

#include "check_instruments.h"
#include "check_tracks.h"
#include "exception_text.h"
#include "json_writer.h"
#include "stringf.h"
#include "vgm_audio_renderer.h"

namespace
{
	using ctrmml_cmd::CheckMessage;
	using ctrmml_cmd::CheckReport;

	class StderrCapture
	{
	public:
		StderrCapture() : old_buf(std::cerr.rdbuf(buffer.rdbuf())) {}
		~StderrCapture() { std::cerr.rdbuf(old_buf); }
		std::string str() const { return buffer.str(); }

	private:
		std::ostringstream buffer;
		std::streambuf *old_buf;
	};

	// Reads the first line of `path:line:col: message`. Other text is a
	// message without a position.
	CheckMessage parse_message(const std::string &text, const char *code)
	{
		CheckMessage message;
		message.code = code;
		message.message = text.substr(0, text.find('\n'));
		const size_t location_end = message.message.find(": ");
		if (location_end == std::string::npos)
			return message;
		const std::string location = message.message.substr(0, location_end);
		const size_t col = location.rfind(':');
		const size_t line = col == std::string::npos || col == 0 ? std::string::npos : location.rfind(':', col - 1);
		if (line == std::string::npos
				|| std::sscanf(location.c_str() + line, ":%u:%u", &message.line, &message.col) != 2)
		{
			message.line = 0;
			return message;
		}
		message.path = location.substr(0, line);
		message.message.erase(0, location_end + 2);
		return message;
	}

	// ctrmml prints a warning as a line with its position, then the source line.
	std::vector<CheckMessage> parse_warnings(const std::string &printed, const std::string &path)
	{
		std::vector<CheckMessage> warnings;
		std::istringstream in(printed);
		std::string line;
		while (std::getline(in, line))
		{
			if (line.empty())
				continue;
			CheckMessage warning = parse_message(line, "parse_warning");
			if (warning.line != 0)
			{
				if (warning.path.empty())
					warning.path = path;
				// The column counts from 0, but the parser has advanced past the
				// character except for the end of a PSG envelope.
				if (warning.message.rfind("PSG envelope", 0) == 0)
					++warning.col;
				std::getline(in, line);
			}
			warnings.push_back(warning);
		}
		return warnings;
	}

	// The error that stops playback in its first sample; empty if there is none.
	std::string find_playback_error(const std::shared_ptr<Song> &song)
	{
		try
		{
			VgmAudioRenderer renderer(song, 0, false);
			renderer.setup_stream(44100);
			WAVE_32BS sample{};
			renderer.get_sample(&sample, 1);
			return renderer.last_error();
		}
		catch (...)
		{
			return current_exception_text();
		}
	}

	// A panning error replaces the warning for the same event. If the event is
	// in a macro, which other channels may use, only the warning stays.
	void add_playback_error(CheckReport &report, const CheckMessage &error)
	{
		auto warning = report.warnings.end();
		if (error.message.rfind("Panning not supported for PSG channels", 0) == 0)
		{
			warning = std::find_if(report.warnings.begin(), report.warnings.end(), [&](const CheckMessage &candidate) {
				return candidate.code == "playback_unsupported_warning"
						&& candidate.line == error.line && candidate.col == error.col;
			});
		}
		if (warning != report.warnings.end())
		{
			if (warning->message.find(", macro *") != std::string::npos)
				return;
			report.warnings.erase(warning);
		}
		report.errors.push_back(error);
	}

	void write_messages(JsonWriter &json, const char *key, const std::vector<CheckMessage> &messages)
	{
		json.begin_array(key);
		for (const CheckMessage &message : messages)
		{
			json.begin_object()
					.field("message", message.message)
					.field("path", message.path)
					.field("line", message.line)
					.field("col", message.col)
					.field("length", message.length)
					.field("code", message.code)
					.end_object();
		}
		json.end_array();
	}
}

namespace ctrmml_cmd
{
	CheckReport check(const MmlSource &source, const std::string &path, CompiledSong *out_compiled)
	{
		CheckReport report;
		CompiledSong compiled;
		StderrCapture capture;
		try
		{
			compiled = compile_mml(source);
		}
		catch (std::exception &e)
		{
			report.errors.push_back(parse_message(e.what(), "parse_error"));
			report.errors.back().raw = e.what();
		}
		report.warnings = parse_warnings(capture.str(), path);
		if (!compiled.song)
			return report;

		report.errors = check_instruments(*compiled.song, source, path);
		const std::vector<CheckMessage> warnings = check_tracks(*compiled.song, path);
		report.warnings.insert(report.warnings.end(), warnings.begin(), warnings.end());
		if (report.errors.empty())
		{
			const std::string playback_error = find_playback_error(compiled.song);
			if (!playback_error.empty())
			{
				CheckMessage error = parse_message(playback_error, "playback_error");
				error.raw = "Playback error: " + playback_error;
				add_playback_error(report, error);
			}
		}

		if (out_compiled)
			*out_compiled = std::move(compiled);
		return report;
	}

	std::string check_report_json(const CheckReport &report)
	{
		JsonWriter json;
		json.begin_object().field("ok", report.ok());
		write_messages(json, "errors", report.errors);
		write_messages(json, "warnings", report.warnings);
		return json.end_object().str();
	}

	std::string format_message(const CheckMessage &message)
	{
		if (!message.raw.empty())
			return message.raw;
		return stringf("%s:%u:%u: ", message.path.c_str(), message.line, message.col) + message.message;
	}

	CheckMessage message_at(const std::shared_ptr<InputRef> &position, const std::string &path,
			const std::string &text, const std::string &code)
	{
		CheckMessage message;
		message.message = text;
		message.path = path;
		message.code = code;
		message.length = 1;
		if (position)
		{
			message.line = position->get_line() + 1;
			message.col = position->get_column() + 1;
		}
		return message;
	}
}

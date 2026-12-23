#include "mml_compile.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

#include "mml_input.h"

namespace
{
	std::string format_input_error(InputError &e, const std::string &filename)
	{
		auto ref = e.get_reference();
		std::string message = e.what();
		if (!message.empty() && message[0] == ':')
			message = filename + message;
		if (ref)
		{
			std::string caret(ref->get_column(), ' ');
			caret.push_back('^');
			const std::string &line = ref->get_line_contents();
			if (!line.empty())
				return message + "\n" + line + "\n" + caret;
		}
		return message;
	}

	std::string path_with_trailing_sep(const std::filesystem::path &path)
	{
		std::string value = path.string();
		if (!value.empty())
		{
			char last = value.back();
			if (last != '/' && last != '\\')
				value.push_back(std::filesystem::path::preferred_separator);
		}
		return value;
	}

	// ctrmml reads the first value of these tags without a check that they
	// have one.
	void reject_empty_tags(Song &song, const std::string &text)
	{
		for (const auto &[id, track] : song.get_track_map())
		{
			for (const Event &event : track.get_events())
			{
				if (event.type == Event::PLATFORM && song.get_platform_command(event.param).empty())
					throw InputError(event.reference, "empty platform command");
			}
		}

		std::istringstream in(text);
		std::string line;
		for (int line_no = 0; std::getline(in, line); line_no++)
		{
			const std::string key = line.substr(0, line.find_first_of(" \t\r"));
			uint16_t id = 0;
			if (std::sscanf(key.c_str(), "@%hu", &id) == 1 && song.check_tag(key) && song.get_tag(key).empty())
				throw InputError(std::make_shared<InputRef>("", line, line_no, 0), ("empty instrument " + key).c_str());
		}
	}
}

CompileResult compile_mml_text(const std::string &text, const std::string &base_path, const std::string &display_name)
{
	std::istringstream in(text);
	CompileResult result{};
	try

	{
		auto song = std::make_shared<Song>();
		auto tracks = std::make_shared<std::map<int, TrackInfo>>();
		auto lines = std::make_shared<CompileLineMap>();

		std::filesystem::path base = std::filesystem::absolute(base_path);
		song->add_tag("include_path", path_with_trailing_sep(base));

		MML_Input input(song.get());

		std::string line;
		int line_no = 0;
		while (std::getline(in, line))

		{
			try

			{
				if (!line.empty() && line.back() == '\r')
					line.pop_back();
				// One column per character, so that positions match the source.
				std::replace(line.begin(), line.end(), '\t', ' ');
				input.read_line(line, line_no);
				lines->insert({line_no, input.get_track_map()});
			}
			catch (InputError &e)

			{
				result.error = format_input_error(e, display_name);
				return result;
			}
			catch (std::exception &e)

			{
				result.error = "line " + std::to_string(line_no + 1) + ": " + e.what() + " [" + line + "]";
				return result;
			}
			line_no++;
		}

		reject_empty_tags(*song, text);

		for (auto it = song->get_track_map().begin(); it != song->get_track_map().end(); ++it)

		{
			if (it->first >= kChannelTrackCount)
				break;
			tracks->emplace(it->first, TrackInfoGenerator(*song, it->second));
		}

		result.song = song;
		result.tracks = tracks;
		result.lines = lines;
		return result;
	}
	catch (InputError &e)

	{
		result.error = format_input_error(e, display_name);
	}
	catch (std::exception &e)

	{
		result.error = e.what();
	}
	catch (...)

	{
		result.error = "unknown exception during compile";
	}

	return result;
}

CompileResult compile_mml_file(const std::string &path)
{
	std::ifstream in(path);
	if (!in)

	{
		CompileResult result{};
		result.error = "failed to open file";
		return result;
	}
	std::ostringstream text;
	text << in.rdbuf();
	std::filesystem::path base = std::filesystem::absolute(path).parent_path();
	return compile_mml_text(text.str(), base.string(), path);
}

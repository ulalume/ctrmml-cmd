#include "song/mml_compile.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "mml_input.h"

namespace
{
	std::string format_input_error(InputError &e, const std::string &source_name)
	{
		std::string message = e.what();
		if (!message.empty() && message[0] == ':')
			message = source_name + message;
		const auto ref = e.get_reference();
		if (ref && !ref->get_line_contents().empty())
			message += "\n" + ref->get_line_contents() + "\n" + std::string(ref->get_column(), ' ') + '^';
		return message;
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

MmlSource mml_file(const std::string &path)
{
	MmlSource source{std::nullopt, std::filesystem::absolute(path).parent_path().string(), path};
	std::ifstream in(path);
	if (in)
	{
		std::ostringstream text;
		text << in.rdbuf();
		source.text = text.str();
	}
	return source;
}

CompiledSong compile_mml(const MmlSource &source)
{
	if (!source.text)
		throw std::runtime_error("failed to open file");

	CompiledSong result;
	result.song = std::make_shared<Song>();
	try
	{
		// ctrmml appends sample names to the directory.
		result.song->add_tag("include_path", (std::filesystem::absolute(source.base_dir) / "").string());

		MML_Input input(result.song.get());
		std::istringstream text(*source.text);
		std::string line;
		for (int line_no = 0; std::getline(text, line); line_no++)
		{
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			// One column per character, so that positions match the source.
			std::replace(line.begin(), line.end(), '\t', ' ');
			try
			{
				input.read_line(line, line_no);
			}
			catch (InputError &)
			{
				throw;
			}
			catch (std::exception &e)
			{
				throw std::runtime_error("line " + std::to_string(line_no + 1) + ": " + e.what() + " [" + line + "]");
			}
			result.lines.emplace(line_no, input.get_track_map());
		}

		reject_empty_tags(*result.song, *source.text);

		for (auto &[id, track] : result.song->get_track_map())
		{
			if (id < kChannelTrackCount)
				result.tracks.emplace(id, TrackInfoGenerator(*result.song, track));
		}
	}
	catch (InputError &e)
	{
		throw std::runtime_error(format_input_error(e, source.name));
	}
	return result;
}

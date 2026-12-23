// Renders MML files from the compiled song and from the song after
// serialize_song() with source locations and deserialize_song(), and requires
// the same WAV, or the same error text for a song that fails during playback.
//
//   playback-song-test [--write-dir <dir>] <file.mml>...
//
// With --write-dir, the WAVs rendered from the deserialized songs are written
// to <dir>, named after the input path with '/' and ' ' replaced by '_', plus
// ".wav".

#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "binary_file.h"
#include "mml_compile.h"
#include "song.h"
#include "song_blob.h"
#include "song_export.h"

namespace
{
	std::string output_name(const std::string &path)
	{
		std::string name = path;
		for (char &c : name)
		{
			if (c == '/' || c == ' ')
				c = '_';
		}
		return name + ".wav";
	}

	// The song's WAV, or the error of its playback.
	std::string render(const std::shared_ptr<Song> &song, std::vector<uint8_t> &wav)
	{
		try
		{
			wav = render_wav(song);
			return std::string();
		}
		catch (std::exception &e)
		{
			return e.what();
		}
	}

	void check_file(const std::string &path, const std::string &write_dir)
	{
		const std::shared_ptr<Song> song = compile_mml(mml_file(path)).song;
		const std::vector<uint8_t> blob = serialize_song(*song, true);
		auto copy = std::make_shared<Song>();
		deserialize_song(blob.data(), blob.size(), *copy);
		// Its samples come only from the serialized data.
		if (!copy->get_tag_map().at("include_path").empty())
			throw std::runtime_error("the deserialized song has include paths");

		std::vector<uint8_t> direct;
		std::vector<uint8_t> via_blob;
		const std::string direct_error = render(song, direct);
		const std::string blob_error = render(copy, via_blob);
		if (!write_dir.empty() && blob_error.empty())
			write_binary_file((std::filesystem::path(write_dir) / output_name(path)).string(), via_blob);
		if (direct_error != blob_error || direct != via_blob)
			throw std::runtime_error("differs: direct: [" + direct_error + "], via blob: [" + blob_error + "]");
		std::cout << "ok: " << path << ' ' << direct_error << '\n';
	}
}

int main(int argc, char **argv)
{
	std::string write_dir;
	std::vector<std::string> files;
	for (int i = 1; i < argc; i++)
	{
		std::string arg = argv[i];
		if (arg == "--write-dir" && i + 1 < argc)
			write_dir = argv[++i];
		else
			files.push_back(arg);
	}
	if (files.empty())
	{
		std::cerr << "usage: playback-song-test [--write-dir <dir>] <file.mml>...\n";
		return 2;
	}

	bool ok = true;
	for (const std::string &file : files)
	{
		try
		{
			check_file(file, write_dir);
		}
		catch (std::exception &e)
		{
			std::cerr << "failed: " << file << ": " << e.what() << '\n';
			ok = false;
		}
	}
	return ok ? 0 : 1;
}

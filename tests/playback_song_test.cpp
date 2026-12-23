// Renders MML files from the compiled song and from the song after
// serialize_song() with source locations and deserialize_song(), and requires
// the same WAV, or the same error text for a song that fails during playback.
//
//   playback-song-test <file.mml>...

#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "export/song_export.h"
#include "song.h"
#include "song/mml_compile.h"
#include "song_blob.h"

namespace
{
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

	void check_file(const std::string &path)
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
		if (direct_error != blob_error || direct != via_blob)
			throw std::runtime_error("differs: direct: [" + direct_error + "], via blob: [" + blob_error + "]");
		std::cout << "ok: " << path << ' ' << direct_error << '\n';
	}
}

int main(int argc, char **argv)
{
	bool ok = true;
	for (int i = 1; i < argc; i++)
	{
		try
		{
			check_file(argv[i]);
		}
		catch (std::exception &e)
		{
			std::cerr << "failed: " << argv[i] << ": " << e.what() << '\n';
			ok = false;
		}
	}
	return ok ? 0 : 1;
}

// Reads frames for `play --hot-reload`, and renders a song with muted channels.
//
//   play-frames-test <file.mml>

#include <algorithm>
#include <cstdint>
#include <exception>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "audio/vgm_audio_renderer.h"
#include "cli/play_frames.h"
#include "song/mml_compile.h"

namespace
{
	constexpr uint32_t kSampleRate = 44100;
	constexpr int kFrames = kSampleRate / 2;
	constexpr int kPsg = 0;
	constexpr int kYm2612 = 2;

	using Masks = std::map<int, uint32_t>;
	using Samples = std::vector<int32_t>;

	bool check(bool condition, const std::string &message)
	{
		if (!condition)
			std::cerr << "FAIL: " << message << '\n';
		return condition;
	}

	//! Reads frames up to the end, or up to the first version of the song.
	PlayChanges read_all(std::istream &in, bool until_text = false)
	{
		PlayChanges changes;
		while (!(until_text && changes.text))
		{
			auto frame = read_play_frame(in);
			if (!frame)
				break;
			changes.add(std::move(*frame));
		}
		return changes;
	}

	bool test_frames()
	{
		bool ok = true;
		std::istringstream in("MUTE 2 1\nMUTE 0 15\r\nMUTE 2 63\nUPDATE 6\nA c\nd\n\nUPDATE 3\nA eMUTE 0 0\nEND\nMUTE 0 1\n");
		const PlayChanges first = read_all(in, true);
		ok &= check(first.text == "A c\nd\n", "the first version of the song");
		ok &= check(first.mute_masks == Masks{{kPsg, 15}, {kYm2612, 63}}, "mutes before the song, the last of each chip");
		const PlayChanges rest = read_all(in);
		ok &= check(rest.text == "A e", "a later version of the song");
		ok &= check(rest.mute_masks == Masks{{kPsg, 0}}, "a mute after a song, before END");
		return ok;
	}

	bool test_malformed_frames()
	{
		bool ok = true;
		for (const char *header : {"MUTE", "MUTE ", "MUTE 2", "MUTE 2 ", "MUTE 2 0x3f", "MUTE 2 1 1", "MUTE 2  1",
				"MUTE -1 1", "MUTE 2 4294967296", "MUTE a 1", "MUTED 2 1", "UPDATE x", "UPDATE 100"})
		{
			std::istringstream in(std::string(header) + "\n");
			ok &= check(!read_play_frame(in), std::string("malformed: ") + header);
		}
		return ok;
	}

	void render(VgmAudioRenderer &renderer, Samples &out)
	{
		std::vector<StereoSample> samples(kFrames, StereoSample{});
		renderer.get_sample(samples.data(), kFrames);
		for (const StereoSample &sample : samples)
			out.insert(out.end(), {sample.left, sample.right});
	}

	//! `text` from the start, and then relinked to another version of itself.
	Samples render_and_relink(const std::string &text, const Masks &masks)
	{
		const MmlSource source{text, ".", "song.mml"};
		Samples out;
		VgmAudioRenderer renderer(compile_mml(source).song, kSampleRate);
		for (const auto &[chip_id, mask] : masks)
			renderer.set_mute_mask(chip_id, mask);
		render(renderer, out);
		renderer.relink_song(compile_mml(source).song);
		render(renderer, out);
		return out;
	}

	bool test_mutes(const std::string &song)
	{
		const std::string silence = "#platform megadrive\nA L r1\n";
		const Masks all = {{kPsg, 0x0f}, {kYm2612, 0x3f}};
		const Samples expected = render_and_relink(silence, all);
		const Samples open = render_and_relink(song, {});
		bool ok = true;
		ok &= check(render_and_relink(song, all) == expected, "a song with all channels muted sounds like silence");
		const auto half = expected.size() / 2;
		for (const Masks &masks : {Masks{}, Masks{{kPsg, 0x0f}}, Masks{{kYm2612, 0x3f}}})
		{
			const Samples samples = render_and_relink(song, masks);
			ok &= check(!std::equal(samples.begin(), samples.begin() + half, expected.begin()), "unmuted channels sound");
			ok &= check(!std::equal(samples.begin() + half, samples.end(), expected.begin() + half),
					"unmuted channels sound after a reload");
			ok &= check(masks.empty() == (samples == open), "muted channels are missing");
		}
		return ok;
	}
}

int main(int argc, char **argv)
{
	if (argc != 2)
	{
		std::cerr << "usage: play-frames-test <file.mml>\n";
		return 2;
	}
	try
	{
		bool ok = test_frames();
		ok &= test_malformed_frames();
		ok &= test_mutes(mml_file(argv[1]).text.value());
		return ok ? 0 : 1;
	}
	catch (std::exception &e)
	{
		std::cerr << "FAIL: " << e.what() << '\n';
		return 1;
	}
}

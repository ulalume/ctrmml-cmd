#include "audio/playback.h"

#include <stdexcept>

#include "audio/libvgm_resampler.h"
#include "common/exception_text.h"
#include "song.h"
#include "song_blob.h"

namespace
{
	std::shared_ptr<Song> read_song(const uint8_t *data, size_t size)
	{
		if (!data)
			throw std::invalid_argument("song data is truncated");
		auto song = std::make_shared<Song>();
		deserialize_song(data, size, *song);
		return song;
	}
}

Playback::Playback() : PreviewPlayback(make_resampler<LibvgmResampler>)
{
}

bool Playback::init(uint32_t rate)
{
	sample_rate = rate;
	return PreviewPlayback::init(rate);
}

bool Playback::load(const uint8_t *data, size_t size, uint32_t start_tick)
{
	renderer.reset();
	set_error("");
	try
	{
		renderer = std::make_unique<VgmAudioRenderer>(read_song(data, size), sample_rate, start_tick);
		renderer->set_ym2612_chip_type(chip_type);
		dc_blocker.reset();
		return true;
	}
	catch (...)
	{
		set_exception_error();
		return false;
	}
}

bool Playback::relink(const uint8_t *data, size_t size)
{
	set_error("");
	if (!is_playing())
		return true;
	std::shared_ptr<Song> song;
	try
	{
		song = read_song(data, size);
		renderer->relink_song(song);
		return true;
	}
	catch (...)
	{
		set_exception_error();
	}
	// A song that cannot be read leaves the other one playing.
	if (song)
		renderer.reset();
	return false;
}

void Playback::set_mute_mask(int chip_id, uint32_t mask)
{
	if (renderer)
		renderer->set_mute_mask(chip_id, mask);
}

void Playback::set_ym2612_chip_type(Ym2612ChipType type)
{
	PreviewPlayback::set_ym2612_chip_type(type);
	if (renderer)
		renderer->set_ym2612_chip_type(type);
}

void Playback::set_stop_at_pcm_end(bool enabled)
{
	if (renderer)
		renderer->set_stop_at_pcm_end(enabled);
}

void Playback::add_song(StereoSample *mix, uint32_t frames)
{
	renderer->get_sample(mix, static_cast<int>(frames));
	if (renderer->is_finished() && !renderer->last_error().empty())
		set_error(renderer->last_error().c_str());
}

void Playback::set_exception_error()
{
	set_error(current_exception_text("not enough memory to play this song"));
}

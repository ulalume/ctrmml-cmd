#include "preview_playback.h"

#include <algorithm>

namespace
{
	constexpr const char *kNoSongs = "this module does not play songs";
}

bool PreviewPlayback::init(uint32_t)
{
	try
	{
		error.reserve(256);
	}
	catch (...)
	{
		return false;
	}
	return true;
}

bool PreviewPlayback::load(const uint8_t *, size_t, uint32_t)
{
	set_error(kNoSongs);
	return false;
}

bool PreviewPlayback::relink(const uint8_t *, size_t)
{
	set_error(kNoSongs);
	return false;
}

void PreviewPlayback::set_ym2612_chip_type(Ym2612ChipType type)
{
	chip_type = type;
	if (preview_synth)
		preview_synth->set_ym2612_chip_type(chip_type);
}

void PreviewPlayback::preview_init(uint32_t rate)
{
	try
	{
		preview_synth = std::make_unique<PreviewSynth>(rate, chip_type, resampler_factory);
	}
	catch (...)
	{
		preview_synth.reset();
	}
	// The output stage is the song's while one plays.
	if (!is_playing())
		dc_blocker.reset();
}

void PreviewPlayback::render(float *left, float *right, uint32_t frames)
{
	const bool has_song = is_playing();
	const bool has_preview = preview_synth && preview_synth->is_active();
	if (!has_song && !has_preview)
	{
		std::fill(left, left + frames, 0.0f);
		std::fill(right, right + frames, 0.0f);
		return;
	}

	std::fill(mix, mix + frames, StereoSample{});
	if (has_song)
		add_song(mix, frames);
	if (has_preview)
		preview_synth->render(mix, static_cast<int>(frames));

	for (uint32_t i = 0; i < frames; ++i)
		dc_blocker.to_output(mix[i].left, mix[i].right, left[i], right[i]);
}

void PreviewPlayback::add_song(StereoSample *, uint32_t)
{
}

void PreviewPlayback::set_error(const char *text)
{
	try
	{
		error = text;
	}
	catch (...)
	{
	}
}

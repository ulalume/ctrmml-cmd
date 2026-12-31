#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

#include "audio/vgm_audio_renderer.h"
#include "preview/preview_playback.h"

//! A song and the preview synth mixed into one output through a DC blocker:
//! the audio of the player module.
class Playback : public PreviewPlayback
{
public:
	Playback();

	bool init(uint32_t sample_rate) override;
	//! Plays a song from serialize_song().
	bool load(const uint8_t *data, size_t size, uint32_t start_tick) override;
	//! Does nothing when no song plays. If it fails, playback stops only if
	//! the data was good.
	bool relink(const uint8_t *data, size_t size) override;
	void stop() override { renderer.reset(); }
	bool is_playing() const override { return renderer && !renderer->is_finished(); }
	uint32_t ticks() const override { return renderer ? renderer->ticks() : 0; }
	void set_mute_mask(int chip_id, uint32_t mask) override;
	void set_ym2612_chip_type(Ym2612ChipType chip_type) override;
	void set_stop_at_pcm_end(bool enabled) override;

private:
	void add_song(StereoSample *mix, uint32_t frames) override;
	//! Records the text of the exception being handled.
	void set_exception_error();

	uint32_t sample_rate = 44100;
	std::unique_ptr<VgmAudioRenderer> renderer;
};

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "dc_blocker.h"
#include "preview_synth.h"
#include "resampler.h"

//! The audio of a player module: the preview synth through a DC blocker. It
//! refuses songs; a class that plays them overrides their functions.
class PreviewPlayback
{
public:
	//! The most frames one render() call takes.
	static constexpr uint32_t kMaxFrames = 4096;

	explicit PreviewPlayback(ResamplerFactory resampler_factory) : resampler_factory(resampler_factory) {}
	virtual ~PreviewPlayback() = default;

	//! Sets the output rate of later load() calls and makes room for error
	//! text. Returns false if there is no memory for it.
	virtual bool init(uint32_t sample_rate);

	//! Plays a serialized song from `start_tick`. Null `data` stands for bytes
	//! that did not arrive. Returns false with the reason in last_error().
	virtual bool load(const uint8_t *data, size_t size, uint32_t start_tick);
	//! Swaps the playing song for another at the current tick, keeping the
	//! sounding notes. Returns false with the reason in last_error().
	virtual bool relink(const uint8_t *data, size_t size);
	virtual void stop() {}
	virtual bool is_playing() const { return false; }
	virtual uint32_t ticks() const { return 0; }
	virtual void set_mute_mask(int, uint32_t) {}
	virtual void set_stop_at_pcm_end(bool) {}
	//! The last load, relink or playback error; empty if none.
	const std::string &last_error() const { return error; }

	virtual void set_ym2612_chip_type(Ym2612ChipType chip_type);

	//! Starts a new preview synth at `sample_rate`.
	void preview_init(uint32_t sample_rate);
	void preview_deinit() { preview_synth.reset(); }
	//! The preview synth; null before preview_init().
	PreviewSynth *preview() { return preview_synth.get(); }

	//! Renders `frames` (1 to kMaxFrames) of the song and the preview, mixed;
	//! silence when neither plays.
	void render(float *left, float *right, uint32_t frames);

protected:
	//! Adds the playing song to `mix`.
	virtual void add_song(StereoSample *mix, uint32_t frames);
	void set_error(const char *text);

	Ym2612ChipType chip_type = Ym2612ChipType::Ym2612;
	DcBlocker dc_blocker;

private:
	const ResamplerFactory resampler_factory;
	std::unique_ptr<PreviewSynth> preview_synth;
	std::string error;
	StereoSample mix[kMaxFrames];
};

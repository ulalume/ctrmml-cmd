#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/libvgm_resampler.h"
#include "driver.h"
#include "preview/sn76496_chip.h"
#include "preview/ym2612_chip.h"
#include "song.h"
#include "vgm.h"

//! Renders a song with the emulated chips of the console.
class VgmAudioRenderer : private VGM_Interface
{
public:
	//! Throws if the song cannot be played.
	VgmAudioRenderer(std::shared_ptr<Song> song, uint32_t sample_rate, uint32_t start_tick = 0);

	//! Adds `count` samples to `output`. An error ends the song.
	void get_sample(StereoSample *output, int count);
	bool is_finished() const { return finished; }
	const std::string &last_error() const { return error; }
	uint32_t ticks() const { return driver->get_player_ticks(); }
	int loop_count() const { return driver->get_loop_count(); }

	//! Silences the channels whose bits are set, also after relink_song().
	//! `chip_id` is that of VGM: 0 for the PSG and 2 for the YM2612; others
	//! are ignored.
	void set_mute_mask(int chip_id, uint32_t mask);
	void set_ym2612_chip_type(Ym2612ChipType chip_type);
	//! Finish playback once PCM output ends: the DAC stream reaches the end
	//! of its sample, or the DAC is switched off after being enabled.
	void set_stop_at_pcm_end(bool enabled) { stop_at_pcm_end = enabled; }
	//! Swaps the song at the current tick, keeping the sounding notes.
	void relink_song(std::shared_ptr<Song> new_song);

private:
	void write(uint8_t command, uint16_t port, uint16_t reg, uint16_t data) override;
	void dac_setup(uint8_t sid, uint8_t chip_id, uint32_t port, uint32_t reg, uint8_t db_id) override;
	void dac_start(uint8_t sid, uint32_t start, uint32_t length, uint32_t freq) override;
	void dac_stop(uint8_t sid) override;
	void poke32(uint32_t offset, uint32_t data) override;
	void poke16(uint32_t offset, uint16_t data) override;
	void poke8(uint32_t offset, uint8_t data) override;
	void stop() override;
	void datablock(uint8_t dbtype, uint32_t dbsize, const uint8_t *db, uint32_t maxsize,
			uint32_t mask = 0xffffffff, uint32_t flags = 0, uint32_t offset = 0) override;

	void step_dac_stream();

	//! The samples that the driver sends to the YM2612's DAC.
	struct DacStream
	{
		std::vector<uint8_t> data;
		uint8_t port = 0;
		uint8_t reg = 0;
		bool active = false;
		uint32_t position = 0;
		uint32_t length = 0;
		uint32_t rate = 0;
		uint32_t counter = 0;
	};

	uint32_t sample_rate;
	float delta_time = 0;
	bool finished = false;
	bool stop_at_pcm_end = false;
	bool dac_enabled = false;
	std::string error;

	std::optional<Sn76496Chip> sn76496;
	std::optional<Ym2612Chip> ym2612;
	std::optional<LibvgmResampler> sn76496_output;
	std::optional<LibvgmResampler> ym2612_output;
	DacStream dac;

	std::shared_ptr<Song> song;
	std::shared_ptr<Driver> driver;
};

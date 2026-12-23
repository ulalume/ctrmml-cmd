#pragma once

#include <cstdint>

#include <resampler/EmuStructs.h>
#include <resampler/Resampler.h>

#include "audio/lowpass_filter.h"

//! A chip emulator whose output is low-passed at the chip's own rate and then
//! resampled.
class SoundDevice
{
public:
	SoundDevice(const SoundDevice &) = delete;
	SoundDevice &operator=(const SoundDevice &) = delete;
	virtual ~SoundDevice();

	virtual void write(uint8_t port, uint8_t reg, uint8_t data) = 0;
	//! Silences the channels whose bits are set.
	virtual void set_mute_mask(uint32_t mask) = 0;
	//! Adds `count` samples to `output`.
	void get_sample(WAVE_32BS *output, int count);

protected:
	//! `volume` is 0x100 for the level of the emulator.
	SoundDevice(uint32_t chip_rate, uint32_t output_rate, uint16_t volume);
	//! Call this last in the constructor: it may render a first sample.
	void start_resampler();
	//! Renders at the chip's rate.
	virtual void render(DEV_SMPL **outputs, uint32_t samples) = 0;

private:
	static void stream_update(void *device, UINT32 samples, DEV_SMPL **outputs);

	LowPassFilter lowpass;
	RESMPL_STATE resampler{};
};

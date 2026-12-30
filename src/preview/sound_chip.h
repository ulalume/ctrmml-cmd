#pragma once

#include <cstdint>

#include "lowpass_filter.h"

//! A sample of a mix. Full scale is 2^23.
struct StereoSample
{
	int32_t left;
	int32_t right;
};

//! An emulated chip, which runs at a sample rate of its own.
class SoundChip
{
public:
	SoundChip(const SoundChip &) = delete;
	SoundChip &operator=(const SoundChip &) = delete;
	virtual ~SoundChip() = default;

	uint32_t sample_rate() const { return rate; }
	//! The factor from the samples of the chip to those of a mix.
	int32_t mix_level() const { return level; }

	virtual void write(uint8_t port, uint8_t reg, uint8_t data) = 0;
	//! Silences the channels whose bits are set.
	virtual void set_mute_mask(uint32_t mask) = 0;
	//! Runs the chip for `count` samples. Full scale is 2^15.
	virtual void generate(int32_t *left, int32_t *right, uint32_t count) = 0;

	//! Runs the chip through the low-pass filter of the console.
	void render(int32_t *left, int32_t *right, uint32_t count)
	{
		generate(left, right, count);
		for (uint32_t i = 0; i < count; i++)
			lowpass.apply(left[i], right[i]);
	}

protected:
	SoundChip(uint32_t sample_rate, int32_t mix_level) : rate(sample_rate), level(mix_level), lowpass(sample_rate) {}

private:
	const uint32_t rate;
	const int32_t level;
	LowPassFilter lowpass;
};

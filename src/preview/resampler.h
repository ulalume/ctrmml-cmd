#pragma once

#include <cstdint>
#include <memory>

#include "sound_chip.h"

//! Brings a chip to the output rate.
class Resampler
{
public:
	virtual ~Resampler() = default;

	//! Adds the next sample of the chip to `mix`.
	virtual void add_sample(StereoSample &mix) = 0;
};

//! Makes a resampler for a chip that outlives it.
using ResamplerFactory = std::unique_ptr<Resampler> (*)(SoundChip &chip, uint32_t output_rate);

template <typename T>
std::unique_ptr<Resampler> make_resampler(SoundChip &chip, uint32_t output_rate)
{
	return std::make_unique<T>(chip, output_rate);
}

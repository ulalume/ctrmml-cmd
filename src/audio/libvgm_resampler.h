#pragma once

#include <cstdint>

#include <resampler/Resampler.h>

#include "preview/resampler.h"

//! The resampler of libvgm.
class LibvgmResampler : public Resampler
{
public:
	//! Runs the chip for its first sample.
	LibvgmResampler(SoundChip &chip, uint32_t output_rate);
	LibvgmResampler(const LibvgmResampler &) = delete;
	LibvgmResampler &operator=(const LibvgmResampler &) = delete;
	~LibvgmResampler() override;

	void add_sample(StereoSample &mix) override;

private:
	RESMPL_STATE state{};
};

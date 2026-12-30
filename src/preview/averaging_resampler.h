#pragma once

#include "resampler.h"

//! Takes the mean of the chip's output over the time of each output sample.
//! A chip sample across the border of two counts for each by its share.
class AveragingResampler : public Resampler
{
public:
	AveragingResampler(SoundChip &chip, uint32_t output_rate);

	void add_sample(StereoSample &mix) override;

private:
	SoundChip &chip;
	const uint32_t output_rate;

	//! The chip sample in use and the rest of its time. The unit of time is
	//! 1 / (chip rate * output rate) seconds: a chip sample takes
	//! `output_rate` units, an output sample as many as the chip's rate.
	int32_t left = 0;
	int32_t right = 0;
	uint32_t time_left = 0;
};

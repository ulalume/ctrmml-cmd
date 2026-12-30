#include "averaging_resampler.h"

#include <algorithm>

AveragingResampler::AveragingResampler(SoundChip &chip, uint32_t output_rate) : chip(chip), output_rate(output_rate)
{
}

void AveragingResampler::add_sample(StereoSample &mix)
{
	const uint32_t duration = chip.sample_rate();
	int64_t left_sum = 0;
	int64_t right_sum = 0;
	for (uint32_t time = 0; time < duration;)
	{
		if (time_left == 0)
		{
			chip.render(&left, &right, 1);
			time_left = output_rate;
		}
		const uint32_t share = std::min(time_left, duration - time);
		left_sum += static_cast<int64_t>(left) * share;
		right_sum += static_cast<int64_t>(right) * share;
		time_left -= share;
		time += share;
	}
	mix.left += static_cast<int32_t>(left_sum * chip.mix_level() / duration);
	mix.right += static_cast<int32_t>(right_sum * chip.mix_level() / duration);
}

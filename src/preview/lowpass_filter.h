#pragma once

#include <cstdint>

//! First-order low-pass filter of a stereo signal, like the console's analog
//! output stage: the RC circuit y' = w (x - y), solved in steps of a sample
//! with the new y on the right side.
struct LowPassFilter
{
	static constexpr double kCutoffHz = 3390.0;

	explicit LowPassFilter(uint32_t sample_rate)
	{
		constexpr double kAngularCutoff = 2.0 * 3.14159265358979323846 * kCutoffHz;
		weight = static_cast<int32_t>(65536.0 * kAngularCutoff / (kAngularCutoff + sample_rate));
	}

	void apply(int32_t &left, int32_t &right)
	{
		y_left += step(left, y_left);
		y_right += step(right, y_right);
		left = y_left;
		right = y_right;
	}

private:
	int32_t step(int32_t x, int32_t y) const
	{
		return static_cast<int32_t>((static_cast<int64_t>(x) - y) * weight >> 16);
	}

	int32_t weight; // 0.16 fixed point
	int32_t y_left = 0;
	int32_t y_right = 0;
};

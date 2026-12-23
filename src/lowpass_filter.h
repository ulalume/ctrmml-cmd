#pragma once

#include <cstdint>

//! First-order low-pass filter of a stereo signal, like the console's analog
//! output stage.
struct LowPassFilter
{
	static constexpr double kCutoffHz = 3390.0;

	explicit LowPassFilter(uint32_t sample_rate)
	{
		constexpr double kPi = 3.14159265358979323846;
		const double rc = 1.0 / (2.0 * kPi * kCutoffHz);
		const double dt = 1.0 / sample_rate;
		alpha = static_cast<int32_t>(65536.0 * dt / (dt + rc));
	}

	void apply(int32_t &l, int32_t &r)
	{
		l = last_l = step(l, last_l);
		r = last_r = step(r, last_r);
	}

private:
	int32_t step(int32_t in, int32_t last) const
	{
		return static_cast<int32_t>((static_cast<int64_t>(in) * alpha
				+ static_cast<int64_t>(last) * (65536 - alpha)) >> 16);
	}

	int32_t alpha; // 0.16 fixed point
	int32_t last_l = 0;
	int32_t last_r = 0;
};

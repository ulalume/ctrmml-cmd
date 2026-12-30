#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

#include "audio/libvgm_resampler.h"
#include "preview/averaging_resampler.h"
#include "preview/dc_blocker.h"
#include "preview/lowpass_filter.h"
#include "preview/preview_synth.h"
#include "preview/sn76496_chip.h"
#include "preview/ym2612_chip.h"

namespace
{
	constexpr uint32_t kYm2612Clock = 7670454;
	constexpr uint32_t kSampleRate = 44100;
	constexpr uint32_t kPsgChipRate = 223723;
	constexpr uint32_t kSn76496Clock = 3579545;

	bool check(bool condition, const char *message)
	{
		if (!condition)
			std::cerr << "FAIL: " << message << '\n';
		return condition;
	}

	void configure_loud_note(Ym2612Chip &device, int channels)
	{
		for (int channel = 0; channel < channels; ++channel)
		{
			const uint8_t port = channel < 3 ? 0 : 1;
			const uint8_t index = static_cast<uint8_t>(channel % 3);
			device.write(port, static_cast<uint8_t>(0xb0 + index), 0x07);
			device.write(port, static_cast<uint8_t>(0xb4 + index), 0xc0);

			for (uint8_t slot = 0; slot < 4; ++slot)
			{
				const uint8_t offset = static_cast<uint8_t>(index + slot * 4);
				device.write(port, static_cast<uint8_t>(0x30 + offset), 0x01);
				device.write(port, static_cast<uint8_t>(0x40 + offset), 0x00);
				device.write(port, static_cast<uint8_t>(0x50 + offset), 0x1f);
				device.write(port, static_cast<uint8_t>(0x60 + offset), 0x00);
				device.write(port, static_cast<uint8_t>(0x70 + offset), 0x00);
				device.write(port, static_cast<uint8_t>(0x80 + offset), 0x0f);
			}

			device.write(port, static_cast<uint8_t>(0xa4 + index), 0x2a);
			device.write(port, static_cast<uint8_t>(0xa0 + index), 0x84);
			const uint8_t key_channel = static_cast<uint8_t>(channel < 3 ? channel : channel + 1);
			device.write(0, 0x28, static_cast<uint8_t>(0xf0 | key_channel));
		}
	}

	std::vector<int32_t> render_left(Ym2612Chip &device, uint32_t frames)
	{
		std::vector<int32_t> left(frames);
		std::vector<int32_t> right(frames);
		device.generate(left.data(), right.data(), frames);
		return left;
	}

	float normalized_peak(const std::vector<int32_t> &samples)
	{
		int32_t peak = 0;
		for (int32_t sample : samples)
			peak = std::max(peak, static_cast<int32_t>(std::abs(static_cast<int64_t>(sample))));
		return static_cast<float>(peak) / 32768.0f;
	}

	bool test_gain_staging()
	{
		Ym2612Chip six_channels(kYm2612Clock);
		configure_loud_note(six_channels, 6);
		const float six_peak = normalized_peak(render_left(six_channels, kSampleRate));

		Ym2612Chip three_channels(kYm2612Clock);
		configure_loud_note(three_channels, 3);
		const float three_peak = normalized_peak(render_left(three_channels, kSampleRate));

		std::cout << "FM peaks: 6ch=" << six_peak << ", 3ch=" << three_peak << '\n';
		bool ok = true;
		ok &= check(six_peak > 0.90f && six_peak <= 1.01f,
				"six-channel FM peak should be approximately full scale");
		ok &= check(three_peak > 0.10f && three_peak < 1.0f,
				"three-channel FM peak should remain below full scale");
		return ok;
	}

	bool test_chip_types()
	{
		bool ok = true;
		Ym2612Chip ladder(kYm2612Clock, Ym2612ChipType::Ym2612);
		auto ladder_idle = render_left(ladder, 16);
		for (int32_t sample : ladder_idle)
			ok &= check(sample == 504, "YM2612 raw idle output should be exactly 504");

		Ym2612Chip clean(kYm2612Clock, Ym2612ChipType::Ym3438);
		auto clean_idle = render_left(clean, 16);
		for (int32_t sample : clean_idle)
			ok &= check(sample == 0, "YM3438 raw idle output should be exactly zero");

		configure_loud_note(ladder, 1);
		configure_loud_note(clean, 1);
		ok &= check(normalized_peak(render_left(ladder, kSampleRate / 10)) > 0.01f,
				"YM2612 mode should render a note");
		ok &= check(normalized_peak(render_left(clean, kSampleRate / 10)) > 0.01f,
				"YM3438 mode should render a note");
		return ok;
	}

	bool test_dc_blocker()
	{
		constexpr float raw_dc = 504.0f / 32768.0f;
		DcBlocker blocker;
		blocker.reset();

		double settled_sum = 0.0;
		for (uint32_t frame = 0; frame < kSampleRate; ++frame)
		{
			float left = raw_dc;
			float right = raw_dc;
			blocker.process(left, right);
			if (frame >= kSampleRate / 2)
				settled_sum += left;
		}
		const double settled_mean = settled_sum / static_cast<double>(kSampleRate / 2);
		std::cout << "DC means: raw=" << raw_dc << ", settled=" << settled_mean << '\n';
		return check(raw_dc > 0.015f, "raw YM2612 DC should be present") &&
				check(std::abs(settled_mean) < 1.0e-6, "DC blocker output should converge to zero mean");
	}

	// Gain of the filter for a sine.
	double filtered_gain(double frequency)
	{
		constexpr double amplitude = 1000000.0;
		constexpr double pi = 3.14159265358979323846;
		LowPassFilter filter(kPsgChipRate);
		int32_t peak = 0;
		for (uint32_t i = 0; i < kPsgChipRate / 50; ++i)
		{
			int32_t left = static_cast<int32_t>(amplitude * std::sin(2.0 * pi * frequency * i / kPsgChipRate));
			int32_t right = left;
			filter.apply(left, right);
			if (i >= kPsgChipRate / 100)
				peak = std::max(peak, std::abs(left));
		}
		return peak / amplitude;
	}

	bool test_lowpass_response()
	{
		const double cutoff_db = 20.0 * std::log10(filtered_gain(LowPassFilter::kCutoffHz));
		bool ok = true;
		ok &= check(filtered_gain(100.0) > 0.99, "low-pass should pass 100 Hz unattenuated");
		ok &= check(cutoff_db < -2.5 && cutoff_db > -3.5, "low-pass should be about -3 dB at its cutoff");
		return ok;
	}

	// Peak-to-peak span of a PSG tone, once the filter has settled.
	int32_t psg_span(uint16_t period)
	{
		Sn76496Chip device(kSn76496Clock);
		LibvgmResampler resampler(device, kSampleRate);
		device.write(0, 0, 0x80 | (period & 0x0f));
		device.write(0, 0, (period >> 4) & 0x3f);
		device.write(0, 0, 0x90); // channel 0 at full volume
		std::vector<StereoSample> out(kSampleRate);
		for (StereoSample &sample : out)
			resampler.add_sample(sample);
		const auto [low, high] = std::minmax_element(out.begin() + kSampleRate / 2, out.end(),
				[](const StereoSample &a, const StereoSample &b) { return a.left < b.left; });
		return high->left - low->left;
	}

	bool test_device_lowpass()
	{
		// About 14 kHz and 873 Hz.
		return check(psg_span(0x008) * 3 < psg_span(0x080), "a high PSG tone should be quieter than a low one");
	}

	// Peak-to-peak span of the preview's left output over `frames`.
	int32_t preview_span(PreviewSynth &preview, uint32_t frames)
	{
		std::vector<StereoSample> out(frames, StereoSample{});
		preview.render(out.data(), static_cast<int>(frames));
		int32_t low = INT32_MAX;
		int32_t high = INT32_MIN;
		for (const auto &sample : out)
		{
			low = std::min(low, sample.left);
			high = std::max(high, sample.left);
		}
		return high - low;
	}

	bool test_preview_psg_envelope_end()
	{
		// A loop target past the data, and a sustain marker as the last byte.
		const std::vector<uint8_t> loop_out = {0x20, 0x02, 0x40};
		const std::vector<uint8_t> sustain_last = {0x20, 0x01};
		bool ok = true;
		for (const auto *env : {&loop_out, &sustain_last})
		{
			PreviewSynth preview(kSampleRate, Ym2612ChipType::Ym2612, make_resampler<LibvgmResampler>);
			preview.load_psg(env->data(), static_cast<int>(env->size()));
			preview.set_mode(PreviewSynth::Mode::PsgTone);
			preview.note_on(60, 100);
			ok &= check(preview_span(preview, kSampleRate / 10) > 0, "the PSG preview note should sound");
			preview.note_off(60);
			preview_span(preview, kSampleRate / 5);
			ok &= check(preview_span(preview, kSampleRate / 5) == 0,
					"a PSG preview note should end where its envelope data ends");
		}
		return ok;
	}

	// Four sines that sound until key off.
	std::vector<uint8_t> organ_instrument()
	{
		std::vector<uint8_t> fm(30, 0);
		for (int op = 0; op < 4; op++)
		{
			fm[op] = 0x01;      // MUL
			fm[4 + op] = 0x1f;  // AR
			fm[16 + op] = 0x0f; // RR
		}
		fm[28] = 0x07;
		fm[29] = 24 << 1;
		return fm;
	}

	// Holds a note and plays more short ones than there are voices.
	bool test_preview_held_note(PreviewSynth::Mode mode)
	{
		const std::vector<uint8_t> fm = organ_instrument();
		// Holds until key off, then takes 15 frames to end.
		const std::vector<uint8_t> psg = {0x10, 0x01, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x00};
		PreviewSynth preview(kSampleRate, Ym2612ChipType::Ym2612, make_resampler<LibvgmResampler>);
		preview.load_fm(fm.data(), static_cast<int>(fm.size()));
		preview.load_psg(psg.data(), static_cast<int>(psg.size()));
		preview.set_mode(mode);
		preview.note_on(48, 100);
		preview_span(preview, 1000);
		for (uint8_t note = 60; note < 68; note++)
		{
			preview.note_on(note, 100);
			preview_span(preview, 1000);
			preview.note_off(note);
			preview_span(preview, 1000);
		}
		preview_span(preview, kSampleRate / 2);
		return check(preview_span(preview, kSampleRate / 10) > 1000, "short preview notes should not cut a held one");
	}

	// The level of a note without its DC.
	double preview_rms(ResamplerFactory make_resampler, uint32_t rate, PreviewSynth::Mode mode, uint8_t note)
	{
		const std::vector<uint8_t> fm = organ_instrument();
		const std::vector<uint8_t> psg = {0x10, 0x01};
		PreviewSynth preview(rate, Ym2612ChipType::Ym2612, make_resampler);
		preview.load_fm(fm.data(), static_cast<int>(fm.size()));
		preview.load_psg(psg.data(), static_cast<int>(psg.size()));
		preview.set_mode(mode);
		preview.note_on(note, 100);
		preview_span(preview, rate / 10);
		std::vector<StereoSample> out(rate / 2, StereoSample{});
		preview.render(out.data(), static_cast<int>(out.size()));
		double sum = 0;
		double squares = 0;
		for (const StereoSample &sample : out)
		{
			sum += sample.left;
			squares += static_cast<double>(sample.left) * sample.left;
		}
		const double mean = sum / out.size();
		return std::sqrt(squares / out.size() - mean * mean);
	}

	bool test_resamplers()
	{
		bool ok = true;
		for (const uint32_t rate : {44100u, 48000u})
		{
			for (const auto mode : {PreviewSynth::Mode::Fm, PreviewSynth::Mode::PsgTone, PreviewSynth::Mode::WhiteNoise})
			{
				for (const uint8_t note : {36, 60, 84})
				{
					const double averaging = preview_rms(make_resampler<AveragingResampler>, rate, mode, note);
					const double libvgm = preview_rms(make_resampler<LibvgmResampler>, rate, mode, note);
					ok &= check(libvgm > 1000 && std::abs(averaging / libvgm - 1) < 0.03,
							"a preview note should be as loud with either resampler");
				}
			}
		}
		return ok;
	}

	class ConstantChip : public SoundChip
	{
	public:
		ConstantChip() : SoundChip(1000000, 1) {}
		void write(uint8_t, uint8_t, uint8_t) override {}
		void set_mute_mask(uint32_t) override {}
		void generate(int32_t *left, int32_t *right, uint32_t count) override
		{
			for (uint32_t i = 0; i < count; i++)
				left[i] = right[i] = 1000000;
			generated += count;
		}
		uint32_t generated = 0;
	};

	bool test_averaging_resampler()
	{
		bool ok = true;
		for (const uint32_t rate : {44100u, 48000u, 1000000u, 3000000u})
		{
			ConstantChip chip;
			AveragingResampler resampler(chip, rate);
			StereoSample sample{};
			for (uint32_t i = 0; i < rate; i++)
			{
				sample = {1, 2};
				resampler.add_sample(sample);
			}
			ok &= check(chip.generated == chip.sample_rate(), "a second of output should take a second of the chip");
			ok &= check(std::abs(sample.left - 1000001) < 100 && sample.right - sample.left == 1,
					"the resampler should add a constant signal at its level");
		}
		return ok;
	}

	bool test_preview_psg_envelope_rate()
	{
		// Full volume for 30 frames, half a second.
		const std::vector<uint8_t> env = {0xf0, 0xf0, 0x00};
		PreviewSynth preview(kSampleRate, Ym2612ChipType::Ym2612, make_resampler<LibvgmResampler>);
		preview.load_psg(env.data(), static_cast<int>(env.size()));
		preview.set_mode(PreviewSynth::Mode::PsgTone);
		preview.note_on(60, 100);
		preview_span(preview, kSampleRate * 45 / 100);
		bool ok = check(preview_span(preview, kSampleRate / 100) > 0,
				"a PSG preview envelope of 30 frames should last half a second");
		preview_span(preview, kSampleRate / 10);
		ok &= check(preview_span(preview, kSampleRate / 100) == 0,
				"a PSG preview envelope of 30 frames should end after half a second");
		return ok;
	}
}

int main()
{
	bool ok = true;
	ok &= test_gain_staging();
	ok &= test_chip_types();
	ok &= test_dc_blocker();
	ok &= test_lowpass_response();
	ok &= test_device_lowpass();
	ok &= test_averaging_resampler();
	ok &= test_resamplers();
	ok &= test_preview_psg_envelope_end();
	ok &= test_preview_psg_envelope_rate();
	ok &= test_preview_held_note(PreviewSynth::Mode::Fm);
	ok &= test_preview_held_note(PreviewSynth::Mode::PsgTone);
	return ok ? 0 : 1;
}

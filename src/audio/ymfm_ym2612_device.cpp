#include "audio/ymfm_ym2612_device.h"

#include <ymfm_opn.h>

namespace
{
	constexpr uint16_t kVolume = 0x100;
	constexpr uint8_t kKeyRegister = 0x28;
	constexpr int kDacChannel = 5;
}

class YmfmYm2612Device::Chip : private ymfm::ymfm_interface, public ymfm::ym2612
{
public:
	static constexpr uint32_t kAllChannels = fm_engine::ALL_CHANNELS;

	Chip() : ymfm::ym2612(static_cast<ymfm::ymfm_interface &>(*this))
	{
		reset();
	}

	//! One sample of the channels in the mask. The YM3438 adds them without
	//! the discontinuity at zero of the YM2612's DAC.
	output_data generate_channels(uint32_t channels, Ym2612ChipType type)
	{
		output_data output;
		if (type == Ym2612ChipType::Ym2612 && channels == kAllChannels)
		{
			generate(&output);
			return output;
		}

		m_fm.clock(kAllChannels);
		output.clear();
		for (int channel = 0; channel < 6; channel++)
		{
			if ((channels & (1u << channel)) == 0)
				continue;
			output_data one;
			one.clear();
			if (channel == kDacChannel && m_dac_enable)
			{
				const int32_t dac = int16_t(m_dac_data << 7) >> 7;
				one.data[0] = m_fm.regs().ch_output_0(0x102) ? dac : 0;
				one.data[1] = m_fm.regs().ch_output_1(0x102) ? dac : 0;
			}
			else
			{
				m_fm.output(one, 5, 256, 1u << channel);
			}
			for (int side = 0; side < 2; side++)
				output.data[side] += type == Ym2612ChipType::Ym2612 ? dac_discontinuity(one.data[side]) : one.data[side];
		}
		for (int32_t &sample : output.data)
			sample = type == Ym2612ChipType::Ym2612 ? sample * 128 * 64 / (6 * 65) : sample * 128 / 6;
		return output;
	}
};

YmfmYm2612Device::YmfmYm2612Device(uint32_t clock, uint32_t output_rate, Ym2612ChipType type)
		: YmfmYm2612Device(std::make_unique<Chip>(), clock, output_rate, type)
{
}

YmfmYm2612Device::YmfmYm2612Device(std::unique_ptr<Chip> new_chip, uint32_t clock, uint32_t output_rate, Ym2612ChipType type)
		: SoundDevice(new_chip->sample_rate(clock), output_rate, kVolume), chip(std::move(new_chip)), chip_type(type),
		  channels(Chip::kAllChannels)
{
	start_resampler();
}

YmfmYm2612Device::~YmfmYm2612Device() = default;

void YmfmYm2612Device::write(uint8_t port, uint8_t reg, uint8_t data)
{
	if (port == 0 && reg == kKeyRegister)
	{
		const uint8_t channel = data & 0x07;
		const uint8_t operators = data & 0xf0;
		const uint8_t starting = operators & ~keyed_operators[channel];
		if (starting)
		{
			// The chip restarts an envelope if it sees the operator keyed off
			// for a sample. The operators that stay on are left alone.
			chip->write(0, kKeyRegister);
			chip->write(1, (keyed_operators[channel] & ~starting) | channel);
			Chip::output_data ignored;
			chip->generate(&ignored);
		}
		keyed_operators[channel] = operators;
	}
	chip->write(port * 2, reg);
	chip->write(port * 2 + 1, data);
}

void YmfmYm2612Device::render(DEV_SMPL **outputs, uint32_t samples)
{
	for (uint32_t i = 0; i < samples; i++)
	{
		const Chip::output_data sample = chip->generate_channels(channels, chip_type);
		outputs[0][i] = sample.data[0];
		outputs[1][i] = sample.data[1];
	}
}

void YmfmYm2612Device::set_mute_mask(uint32_t mask)
{
	channels = Chip::kAllChannels & ~mask;
}

void YmfmYm2612Device::set_chip_type(Ym2612ChipType type)
{
	chip_type = type;
}

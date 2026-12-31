#include "ym2612_chip.h"

#include <ymfm_opn.h>

namespace
{
	constexpr int32_t kMixLevel = 0x100;
	constexpr uint8_t kKeyRegister = 0x28;
	constexpr int kDacChannel = 5;
}

class Ym2612Chip::Emulator : private ymfm::ymfm_interface, public ymfm::ym2612
{
public:
	static constexpr uint32_t kAllChannels = fm_engine::ALL_CHANNELS;

	Emulator() : ymfm::ym2612(static_cast<ymfm::ymfm_interface &>(*this))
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

Ym2612Chip::Ym2612Chip(uint32_t clock, Ym2612ChipType type)
		: Ym2612Chip(std::make_unique<Emulator>(), clock, type)
{
}

Ym2612Chip::Ym2612Chip(std::unique_ptr<Emulator> new_emulator, uint32_t clock, Ym2612ChipType type)
		: SoundChip(new_emulator->sample_rate(clock), kMixLevel), emulator(std::move(new_emulator)), chip_type(type),
		  channels(Emulator::kAllChannels)
{
}

Ym2612Chip::~Ym2612Chip() = default;

void Ym2612Chip::write(uint8_t port, uint8_t reg, uint8_t data)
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
			emulator->write(0, kKeyRegister);
			emulator->write(1, (keyed_operators[channel] & ~starting) | channel);
			Emulator::output_data ignored;
			emulator->generate(&ignored);
		}
		keyed_operators[channel] = operators;
	}
	emulator->write(port * 2, reg);
	emulator->write(port * 2 + 1, data);
}

void Ym2612Chip::generate(int32_t *left, int32_t *right, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++)
	{
		const Emulator::output_data sample = emulator->generate_channels(channels, chip_type);
		left[i] = sample.data[0];
		right[i] = sample.data[1];
	}
}

void Ym2612Chip::set_mute_mask(uint32_t mask)
{
	channels = Emulator::kAllChannels & ~mask;
}

void Ym2612Chip::set_chip_type(Ym2612ChipType type)
{
	chip_type = type;
}

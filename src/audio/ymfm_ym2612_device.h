#pragma once

#include <memory>

#include "audio/sound_device.h"

enum class Ym2612ChipType
{
	Ym2612 = 0,
	Ym3438 = 1,
};

//! The chip type of a number from JavaScript.
constexpr Ym2612ChipType ym2612_chip_type(int number)
{
	return number == 1 ? Ym2612ChipType::Ym3438 : Ym2612ChipType::Ym2612;
}

class YmfmYm2612Device : public SoundDevice
{
public:
	YmfmYm2612Device(uint32_t clock, uint32_t output_rate, Ym2612ChipType chip_type = Ym2612ChipType::Ym2612);
	~YmfmYm2612Device() override;

	void write(uint8_t port, uint8_t reg, uint8_t data) override;
	void set_mute_mask(uint32_t mask) override;
	void set_chip_type(Ym2612ChipType chip_type);
	void render(DEV_SMPL **outputs, uint32_t samples) override;

private:
	class Chip;

	YmfmYm2612Device(std::unique_ptr<Chip> chip, uint32_t clock, uint32_t output_rate, Ym2612ChipType chip_type);

	std::unique_ptr<Chip> chip;
	Ym2612ChipType chip_type;
	uint32_t channels; //!< The channels to render, one bit each.
	uint8_t keyed_operators[8] = {}; //!< By the channel field of register 0x28.
};

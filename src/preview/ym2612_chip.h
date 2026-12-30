#pragma once

#include <memory>

#include "sound_chip.h"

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

class Ym2612Chip : public SoundChip
{
public:
	explicit Ym2612Chip(uint32_t clock, Ym2612ChipType chip_type = Ym2612ChipType::Ym2612);
	~Ym2612Chip() override;

	void write(uint8_t port, uint8_t reg, uint8_t data) override;
	void set_mute_mask(uint32_t mask) override;
	void generate(int32_t *left, int32_t *right, uint32_t count) override;
	void set_chip_type(Ym2612ChipType chip_type);

private:
	class Emulator;

	Ym2612Chip(std::unique_ptr<Emulator> emulator, uint32_t clock, Ym2612ChipType chip_type);

	std::unique_ptr<Emulator> emulator;
	Ym2612ChipType chip_type;
	uint32_t channels; //!< The channels to render, one bit each.
	uint8_t keyed_operators[8] = {}; //!< By the channel field of register 0x28.
};

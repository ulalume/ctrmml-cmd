#pragma once

#include <memory>

#include "sound_chip.h"

extern "C" struct sn76496;

//! The PSG.
class Sn76496Chip : public SoundChip
{
public:
	explicit Sn76496Chip(uint32_t clock);

	//! The chip has one register, whatever `port` and `reg` are.
	void write(uint8_t port, uint8_t reg, uint8_t data) override;
	void set_mute_mask(uint32_t mask) override;
	void generate(int32_t *left, int32_t *right, uint32_t count) override;

private:
	struct Destroy
	{
		void operator()(sn76496 *chip) const;
	};
	using Emulator = std::unique_ptr<sn76496, Destroy>;

	explicit Sn76496Chip(Emulator emulator);
	static Emulator create(uint32_t clock);

	Emulator emulator;
};

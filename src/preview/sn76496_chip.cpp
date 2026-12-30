#include "sn76496_chip.h"

#include <algorithm>
#include <new>
#include <utility>

#include <sn76496.h>

namespace
{
	// The level of the PSG against the FM, as in the console's mixer.
	constexpr int32_t kMixLevel = 0x49;
}

void Sn76496Chip::Destroy::operator()(sn76496 *chip) const
{
	sn76496_destroy(chip);
}

Sn76496Chip::Emulator Sn76496Chip::create(uint32_t clock)
{
	sn76496_config config{};
	config.clock = clock;
	config.output_rate = 44100;
	config.feedback_mask = 0x8000;
	config.noise_tap1 = 0x01;
	config.noise_tap2 = 0x08;
	config.negate = 1;
	config.clock_divider = 8;
	config.sega = 1;
	Emulator emulator(sn76496_create(&config));
	if (!emulator)
		throw std::bad_alloc();
	return emulator;
}

Sn76496Chip::Sn76496Chip(uint32_t clock) : Sn76496Chip(create(clock))
{
}

Sn76496Chip::Sn76496Chip(Emulator new_emulator)
		: SoundChip(sn76496_sample_rate(new_emulator.get()), kMixLevel), emulator(std::move(new_emulator))
{
}

void Sn76496Chip::write(uint8_t, uint8_t, uint8_t data)
{
	sn76496_write(emulator.get(), data);
}

void Sn76496Chip::set_mute_mask(uint32_t mask)
{
	sn76496_set_mute_mask(emulator.get(), mask);
}

void Sn76496Chip::generate(int32_t *left, int32_t *right, uint32_t count)
{
	sn76496_render(emulator.get(), left, count);
	std::copy_n(left, count, right);
}

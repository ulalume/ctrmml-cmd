#pragma once

#include "audio/sound_device.h"

class MameSn76496Device : public SoundDevice
{
public:
	MameSn76496Device(uint32_t clock, uint32_t output_rate);
	~MameSn76496Device() override;

	void write(uint8_t port, uint8_t reg, uint8_t data) override;
	void set_mute_mask(uint32_t mask) override;

private:
	MameSn76496Device(const DEV_INFO &chip, uint32_t output_rate);
	void render(DEV_SMPL **outputs, uint32_t samples) override;

	void *chip;
};

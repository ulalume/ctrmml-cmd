#include "audio/mame_sn76496_device.h"

#include <stdexcept>

// C headers without extern "C" of their own.
extern "C" {
#include "sn76496/sn76496.h"
#include "sn76496/sn764intf.h"
}

namespace
{
	// The level of the PSG against the FM, as in the console's mixer.
	constexpr uint16_t kVolume = 0x49;

	DEV_INFO start_chip(uint32_t clock)
	{
		SN76496_CFG config{};
		config._genCfg.srMode = DEVRI_SRMODE_NATIVE;
		config._genCfg.clock = clock;
		config._genCfg.smplRate = 44100;
		config.shiftRegWidth = 0x10;
		config.noiseTaps = 0x09;
		config.negate = 1;
		config.clkDiv = 8;
		config.segaPSG = 1;

		DEV_INFO chip{};
		if (devDef_SN76496_MAME.Start(reinterpret_cast<DEV_GEN_CFG *>(&config), &chip))
			throw std::runtime_error("cannot start the SN76496 emulator");
		devDef_SN76496_MAME.Reset(chip.dataPtr);
		return chip;
	}
}

MameSn76496Device::MameSn76496Device(uint32_t clock, uint32_t output_rate)
		: MameSn76496Device(start_chip(clock), output_rate)
{
}

MameSn76496Device::MameSn76496Device(const DEV_INFO &info, uint32_t output_rate)
		: SoundDevice(info.sampleRate, output_rate, kVolume), chip(info.dataPtr)
{
	start_resampler();
}

MameSn76496Device::~MameSn76496Device()
{
	devDef_SN76496_MAME.Stop(chip);
}

void MameSn76496Device::write(uint8_t, uint8_t, uint8_t data)
{
	const auto write_register = reinterpret_cast<DEVFUNC_WRITE_A8D8>(devDef_SN76496_MAME.rwFuncs[0].funcPtr);
	write_register(chip, SN76496_W_REG, data);
}

void MameSn76496Device::render(DEV_SMPL **outputs, uint32_t samples)
{
	devDef_SN76496_MAME.Update(chip, samples, outputs);
}

void MameSn76496Device::set_mute_mask(uint32_t mask)
{
	devDef_SN76496_MAME.SetMuteMask(chip, mask);
}

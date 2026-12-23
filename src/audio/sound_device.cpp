#include "audio/sound_device.h"

SoundDevice::SoundDevice(uint32_t chip_rate, uint32_t output_rate, uint16_t volume)
		: lowpass(chip_rate)
{
	resampler.smpRateSrc = chip_rate;
	resampler.StreamUpdate = &SoundDevice::stream_update;
	resampler.su_DataPtr = this;
	Resmpl_SetVals(&resampler, 0xff, volume, output_rate);
}

SoundDevice::~SoundDevice()
{
	Resmpl_Deinit(&resampler);
}

void SoundDevice::start_resampler()
{
	Resmpl_Init(&resampler);
}

void SoundDevice::get_sample(WAVE_32BS *output, int count)
{
	Resmpl_Execute(&resampler, count, output);
}

void SoundDevice::stream_update(void *device, UINT32 samples, DEV_SMPL **outputs)
{
	auto *self = static_cast<SoundDevice *>(device);
	self->render(outputs, samples);
	for (UINT32 i = 0; i < samples; i++)
		self->lowpass.apply(outputs[0][i], outputs[1][i]);
}

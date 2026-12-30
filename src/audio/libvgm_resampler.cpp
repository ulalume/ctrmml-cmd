#include "audio/libvgm_resampler.h"

LibvgmResampler::LibvgmResampler(SoundChip &chip, uint32_t output_rate)
{
	state.smpRateSrc = chip.sample_rate();
	state.StreamUpdate = [](void *chip, UINT32 samples, DEV_SMPL **outputs) {
		static_cast<SoundChip *>(chip)->render(outputs[0], outputs[1], samples);
	};
	state.su_DataPtr = &chip;
	Resmpl_SetVals(&state, 0xff, static_cast<UINT16>(chip.mix_level()), output_rate);
	Resmpl_Init(&state);
}

LibvgmResampler::~LibvgmResampler()
{
	Resmpl_Deinit(&state);
}

void LibvgmResampler::add_sample(StereoSample &mix)
{
	WAVE_32BS sample{mix.left, mix.right};
	Resmpl_Execute(&state, 1, &sample);
	mix = {sample.L, sample.R};
}

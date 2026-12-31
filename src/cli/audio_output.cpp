#define MINIAUDIO_IMPLEMENTATION
#include "cli/audio_output.h"

#include <stdexcept>

#include <miniaudio.h>

AudioOutput::AudioOutput(VgmAudioRenderer &renderer, uint32_t sample_rate)
		: renderer(renderer), device(std::make_unique<ma_device>())
{
	ma_device_config config = ma_device_config_init(ma_device_type_playback);
	config.playback.format = ma_format_s16;
	config.playback.channels = 2;
	config.sampleRate = sample_rate;
	config.dataCallback = &AudioOutput::data_callback;
	config.pUserData = this;
	if (ma_device_init(nullptr, &config, device.get()) != MA_SUCCESS)
		throw std::runtime_error("audio output failed");
	if (ma_device_start(device.get()) != MA_SUCCESS)
	{
		ma_device_uninit(device.get());
		throw std::runtime_error("audio output failed");
	}
}

AudioOutput::~AudioOutput()
{
	ma_device_uninit(device.get());
}

std::unique_lock<std::mutex> AudioOutput::lock_renderer()
{
	return std::unique_lock<std::mutex>(renderer_mutex);
}

void AudioOutput::data_callback(ma_device *device, void *output, const void *, uint32_t frames)
{
	auto &self = *static_cast<AudioOutput *>(device->pUserData);
	auto *samples = static_cast<int16_t *>(output);
	const auto lock = self.lock_renderer();
	for (uint32_t i = 0; i < frames; ++i)
	{
		StereoSample mix{};
		self.renderer.get_sample(&mix, 1);
		float left, right;
		self.dc_blocker.to_output(mix.left, mix.right, left, right);
		*samples++ = static_cast<int16_t>(left * 32767.0f);
		*samples++ = static_cast<int16_t>(right * 32767.0f);
	}
}

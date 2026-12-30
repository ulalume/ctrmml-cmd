#pragma once

#include <cstdint>
#include <memory>
#include <mutex>

#include "audio/vgm_audio_renderer.h"
#include "preview/dc_blocker.h"

struct ma_device;

//! Plays a renderer on the default audio device while it exists.
class AudioOutput
{
public:
	//! Throws if there is no device to play on.
	AudioOutput(VgmAudioRenderer &renderer, uint32_t sample_rate);
	~AudioOutput();

	//! Hold this to use the renderer.
	std::unique_lock<std::mutex> lock_renderer();

private:
	static void data_callback(ma_device *device, void *output, const void *input, uint32_t frames);

	VgmAudioRenderer &renderer;
	std::mutex renderer_mutex;
	DcBlocker dc_blocker;
	std::unique_ptr<ma_device> device;
};

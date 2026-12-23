#pragma once

#include <cstdint>
#include <mutex>
#include <vector>

#include "dc_blocker.h"
#include "vgm_audio_renderer.h"

struct ma_device;

class AudioOutput
{
public:
	AudioOutput();
	~AudioOutput();

	bool start(VgmAudioRenderer *renderer, uint32_t sample_rate);
	void stop();
	//! Hold this to use the renderer while the output runs.
	std::unique_lock<std::mutex> lock_renderer();

private:
	static void data_callback(ma_device *device, void *output, const void *input, uint32_t frame_count);
	void fill(int16_t *output, uint32_t frames);

	ma_device *device;
	VgmAudioRenderer *renderer;
	std::mutex renderer_mutex;
	bool running;
	DcBlocker dc_blocker;
	std::vector<WAVE_32BS> scratch;
};

#include "export/song_export.h"

#include <algorithm>
#include <stdexcept>

#include "audio/dc_blocker.h"
#include "audio/vgm_audio_renderer.h"
#include "common/binary_file.h"

namespace
{
	constexpr uint32_t kBufferFrames = 2048;
	constexpr uint32_t kSampleRate = 44100;
	constexpr uint32_t kChannels = 2;
	constexpr uint32_t kBitDepth = 16;
	constexpr uint32_t kFrameSize = kChannels * kBitDepth / 8;
	constexpr uint32_t kMaxFrames = kSampleRate * 600;
	constexpr uint32_t kFadeFrames = kSampleRate * 8;
	constexpr int kLoops = 2;
	constexpr size_t kHeaderSize = 68;

	void append_le(std::vector<uint8_t> &out, uint32_t value, int bytes)
	{
		for (; bytes > 0; --bytes, value >>= 8)
			out.push_back(static_cast<uint8_t>(value));
	}

	// RIFF header with a WAVE_FORMAT_EXTENSIBLE fmt chunk, then the data
	// chunk header.
	std::vector<uint8_t> wav_header(uint32_t data_size)
	{
		static const uint8_t kPcmGuid[] = {1, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
		std::vector<uint8_t> out;
		auto append_id = [&out](const char *id) { out.insert(out.end(), id, id + 4); };
		append_id("RIFF");
		append_le(out, kHeaderSize - 8 + data_size, 4);
		append_id("WAVE");
		append_id("fmt ");
		append_le(out, 40, 4);
		append_le(out, 0xfffe, 2);
		append_le(out, kChannels, 2);
		append_le(out, kSampleRate, 4);
		append_le(out, kSampleRate * kFrameSize, 4);
		append_le(out, kFrameSize, 2);
		append_le(out, kBitDepth, 2);
		append_le(out, 22, 2); // size of the extension
		append_le(out, kBitDepth, 2);
		append_le(out, 3, 4); // front left and front right
		out.insert(out.end(), std::begin(kPcmGuid), std::end(kPcmGuid));
		append_id("data");
		append_le(out, data_size, 4);
		return out;
	}
}

std::vector<uint8_t> render_wav(const std::shared_ptr<Song> &song, Ym2612ChipType chip_type)
{
	VgmAudioRenderer renderer(song, kSampleRate);
	renderer.set_ym2612_chip_type(chip_type);

	DcBlocker dc_blocker;
	std::vector<uint8_t> wav(kHeaderSize);
	// The most there can be: growing would copy the samples, and pages that are never written take no memory.
	wav.reserve(kHeaderSize + (kMaxFrames + kBufferFrames + kFadeFrames) * kFrameSize);
	std::vector<WAVE_32BS> samples(kBufferFrames);
	uint32_t frames = 0;
	uint32_t faded_frames = 0;
	bool fading = false;
	while (!renderer.is_finished() && (fading ? faded_frames < kFadeFrames : frames < kMaxFrames))
	{
		const uint32_t count = fading ? std::min(kBufferFrames, kFadeFrames - faded_frames) : kBufferFrames;
		std::fill(samples.begin(), samples.end(), WAVE_32BS{});
		renderer.get_sample(samples.data(), static_cast<int>(count));
		for (uint32_t i = 0; i < count; ++i)
		{
			const float gain = fading ? 1.0f - static_cast<float>(faded_frames + i) / static_cast<float>(kFadeFrames) : 1.0f;
			float left, right;
			dc_blocker.to_output(samples[i].L, samples[i].R, left, right, gain);
			append_le(wav, static_cast<uint32_t>(static_cast<int16_t>(left * 32767.0f)), 2);
			append_le(wav, static_cast<uint32_t>(static_cast<int16_t>(right * 32767.0f)), 2);
		}
		(fading ? faded_frames : frames) += count;
		fading = fading || renderer.loop_count() >= kLoops;
	}
	if (!renderer.last_error().empty())
		throw std::runtime_error(renderer.last_error());

	const std::vector<uint8_t> header = wav_header((frames + faded_frames) * kFrameSize);
	std::copy(header.begin(), header.end(), wav.begin());
	return wav;
}

void export_wav(const MmlSource &source, const std::string &out_path, Ym2612ChipType chip_type)
{
	write_binary_file(out_path, render_wav(compile_mml(source).song, chip_type));
}

void export_vgm(const MmlSource &source, const std::string &out_path)
{
	const std::shared_ptr<Song> song = compile_mml(source).song;
	write_binary_file(out_path, song->get_platform()->get_export_data(*song, 0));
}

#include "audio/vgm_audio_renderer.h"

#include <algorithm>

#include "common/exception_text.h"
#include "platform/md.h"

VgmAudioRenderer::VgmAudioRenderer(std::shared_ptr<Song> new_song, uint32_t sample_rate, uint32_t start_tick)
		: sample_rate(sample_rate), song(std::move(new_song))
{
	driver = song->get_platform()->get_driver(1, this);
	driver->play_song(*song);
	if (start_tick)
		driver->skip_ticks(start_tick);
}

void VgmAudioRenderer::get_sample(StereoSample *output, int count)
{
	try
	{
		for (int i = 0; i < count; i++)
		{
			delta_time += 1.0f / static_cast<float>(sample_rate);
			for (int steps = 0; delta_time > 0 && steps < 100; steps++)
				delta_time -= driver->play_step();
			step_dac_stream();
			sn76496_output->add_sample(output[i]);
			ym2612_output->add_sample(output[i]);
			if (!driver->is_playing())
				finished = true;
		}
	}
	catch (...)
	{
		error = current_exception_text();
		delta_time = -1000; // The driver would run into the error again.
		finished = true;
	}
}

void VgmAudioRenderer::set_mute_mask(int chip_id, uint32_t mask)
{
	if (chip_id == 0)
		sn76496->set_mute_mask(mask);
	else if (chip_id == 2)
		ym2612->set_mute_mask(mask);
}

void VgmAudioRenderer::set_ym2612_chip_type(Ym2612ChipType chip_type)
{
	ym2612->set_chip_type(chip_type);
}

void VgmAudioRenderer::relink_song(std::shared_ptr<Song> new_song)
{
	driver->relink_song(*new_song, ticks());
	song = std::move(new_song);
	finished = false;
}

void VgmAudioRenderer::write(uint8_t command, uint16_t port, uint16_t reg, uint16_t data)
{
	if (command == 0x50)
	{
		sn76496->write(port, reg, data);
	}
	else if (command == 0x52)
	{
		ym2612->write(port, reg, data);
		if (port == 0 && reg == 0x2b)
		{
			const bool enable = (data & 0x80) != 0;
			if (dac_enabled && !enable && stop_at_pcm_end)
				finished = true;
			dac_enabled = enable;
		}
	}
}

void VgmAudioRenderer::dac_setup(uint8_t, uint8_t, uint32_t port, uint32_t reg, uint8_t)
{
	dac.port = port;
	dac.reg = reg;
	dac.active = false;
}

void VgmAudioRenderer::dac_start(uint8_t, uint32_t start, uint32_t length, uint32_t rate)
{
	dac.position = start;
	dac.length = length;
	dac.rate = rate;
	dac.counter = sample_rate;
	dac.active = true;
}

void VgmAudioRenderer::dac_stop(uint8_t)
{
	dac.active = false;
}

void VgmAudioRenderer::step_dac_stream()
{
	if (!dac.active)
		return;
	for (dac.counter += dac.rate; dac.active && dac.counter >= sample_rate; dac.counter -= sample_rate)
	{
		if (dac.position < dac.data.size())
			ym2612->write(dac.port, dac.reg, dac.data[dac.position++]);
		else
			dac.length = 1;
		if (--dac.length == 0)
		{
			dac.active = false;
			finished = finished || stop_at_pcm_end;
		}
	}
}

// The driver gives the clocks of the chips before it writes to them.
void VgmAudioRenderer::poke32(uint32_t offset, uint32_t data)
{
	if (offset == 0x0c)
	{
		sn76496.emplace(data);
		sn76496_output.emplace(*sn76496, sample_rate);
	}
	else if (offset == 0x2c)
	{
		ym2612.emplace(data);
		ym2612_output.emplace(*ym2612, sample_rate);
	}
}

void VgmAudioRenderer::poke16(uint32_t, uint16_t)
{
}

void VgmAudioRenderer::poke8(uint32_t, uint8_t)
{
}

void VgmAudioRenderer::stop()
{
	finished = true;
}

void VgmAudioRenderer::datablock(uint8_t, uint32_t size, const uint8_t *data, uint32_t, uint32_t, uint32_t, uint32_t offset)
{
	// Only the bytes given: the stream ends at the end of the data.
	if (dac.data.size() < offset + size)
		dac.data.resize(offset + size);
	std::copy_n(data, size, dac.data.begin() + offset);
}

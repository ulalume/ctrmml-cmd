#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "audio/ymfm_ym2612_device.h"
#include "song.h"
#include "song/mml_compile.h"

// These throw a std::exception on an error in the MML, in playback or in
// writing the file.

//! Renders a compiled song to the WAV file that export_wav() writes.
std::vector<uint8_t> render_wav(const std::shared_ptr<Song> &song,
		Ym2612ChipType chip_type = Ym2612ChipType::Ym2612);

void export_wav(const MmlSource &source, const std::string &out_path, Ym2612ChipType chip_type);

//! The loop of a VGM file. A file has one loop for all channels.
struct VgmLoop
{
	uint32_t pass = 0;    //!< Samples at 44100 Hz until every channel has looped, or 0 without a loop.
	bool lines_up = true; //!< Whether the loops of all channels line up at its end.
};

VgmLoop export_vgm(const MmlSource &source, const std::string &out_path);

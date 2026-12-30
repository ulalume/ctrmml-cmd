#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "preview/ym2612_chip.h"
#include "song.h"
#include "song/mml_compile.h"

// These throw a std::exception on an error in the MML, in playback or in
// writing the file.

//! Renders a compiled song to the WAV file that export_wav() writes.
std::vector<uint8_t> render_wav(const std::shared_ptr<Song> &song,
		Ym2612ChipType chip_type = Ym2612ChipType::Ym2612);

void export_wav(const MmlSource &source, const std::string &out_path, Ym2612ChipType chip_type);

//! The bytes and the length in samples at 44100 Hz of a VGM file. A file has
//! one loop for all channels.
struct VgmInfo
{
	size_t size = 0;
	size_t pcm_size = 0;
	uint32_t intro = 0;   //!< Up to the loop, or to the end without one.
	uint32_t loop = 0;    //!< 0 without a loop.
	uint32_t pass = 0;    //!< Until every channel has looped, or 0 without a loop.
	bool lines_up = true; //!< Whether the loops of all channels line up at its end.
};

//! An empty path writes nothing.
VgmInfo export_vgm(const MmlSource &source, const std::string &out_path);

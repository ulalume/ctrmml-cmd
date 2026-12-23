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
void export_vgm(const MmlSource &source, const std::string &out_path);

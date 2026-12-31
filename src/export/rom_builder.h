#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "export/mdslink_tool.h"

//! Song numbers from `min` to `max`; none if both are 0 or `min` is larger.
struct IdRange
{
	uint16_t min = 0;
	uint16_t max = 0;
};

struct RomSummary
{
	size_t rom_size = 0;
	size_t seq_size = 0;
	size_t pcm_size = 0;
	uint32_t seq_offset = 0;
	uint32_t pcm_offset = 0;
	IdRange bgm;
	IdRange se;
};

//! Links MML and .mds files and writes them into the embedded player ROM. An
//! empty path writes nothing. Throws a std::exception on failure.
RomSummary build_rom(const std::vector<std::string> &inputs, const std::string &out_path, const TextFiles &texts = {});

//! The sizes and addresses of a ROM, for people to read.
std::string format_rom_summary(const RomSummary &summary);

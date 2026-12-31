#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

struct MdslinkOutput
{
	std::vector<uint8_t> seq_data;
	std::vector<uint8_t> pcm_data;
	std::string asm_header;
	std::string c_header;
	std::string statistics;
	unsigned int song_count = 0;
};

//! Files to write; an empty path writes nothing.
struct MdslinkPaths
{
	std::string seq = "mdsseq.bin";
	std::string pcm = "mdspcm.bin";
	std::string asm_header;
	std::string c_header;
};

//! Files with the text to use for an MML input, by the input.
using TextFiles = std::map<std::string, std::string>;

// These throw a std::exception on failure and print their progress.

//! Links MML and .mds files into one sequence and one PCM bank.
MdslinkOutput link_songs(const std::vector<std::string> &inputs, const TextFiles &texts = {});
void write_mdslink_output(const MdslinkOutput &output, const MdslinkPaths &paths);

//! The song count and the sizes of the outputs, for people to read.
std::string format_mdslink_summary(const MdslinkOutput &output);

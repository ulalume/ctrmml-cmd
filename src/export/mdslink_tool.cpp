#include "export/mdslink_tool.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

#include "common/binary_file.h"
#include "platform/mdsdrv.h"
#include "song/mml_compile.h"
#include "stringf.h"

namespace
{
	RIFF load_mds_file(const std::string &path)
	{
		std::ifstream in(path, std::ios::binary | std::ios::ate);
		if (!in)
			throw std::runtime_error("Couldn't open " + path);
		const std::streamoff size = in.tellg();
		std::vector<uint8_t> data(size > 0 ? static_cast<size_t>(size) : 0);
		in.seekg(0);
		if (data.empty() || !in.read(reinterpret_cast<char *>(data.data()), size))
			throw std::runtime_error("Couldn't read " + path);
		return RIFF(data);
	}

	MmlSource mml_input(const std::string &path, const TextFiles &texts)
	{
		MmlSource source = mml_file(path);
		if (const auto text = texts.find(path); text != texts.end())
			source.text = mml_file(text->second).text;
		return source;
	}

	std::string song_name(const std::string &path)
	{
		const std::string stem = std::filesystem::path(path).stem().string();
		return stem.empty() ? path : stem;
	}

	void write_header(const std::string &path, const std::string &text)
	{
		if (path.empty())
			return;
		std::cout << "writing " << path << " ...\n";
		std::ofstream out(path);
		if (!out)
			throw std::runtime_error("Couldn't write " + path);
		out << text;
	}
}

MdslinkOutput link_songs(const std::vector<std::string> &inputs, const TextFiles &texts)
{
	if (inputs.empty())
		throw std::runtime_error("no input specified");

	MDSDRV_Linker linker;
	for (size_t i = 0; i < inputs.size(); ++i)
	{
		const std::string &path = inputs[i];
		std::cout << "[" << (i + 1) << "/" << inputs.size() << "] " << path << "\n";
		const bool is_mds = path.size() >= 4 && iequal(path.substr(path.size() - 4), ".mds");
		RIFF mds = is_mds ? load_mds_file(path) : MDSDRV_Converter(*compile_mml(mml_input(path, texts)).song).get_mds();
		linker.add_song(mds, song_name(path));
	}

	MdslinkOutput output;
	output.seq_data = linker.get_seq_data();
	output.pcm_data = linker.get_pcm_data();
	output.statistics = linker.get_statistics();
	output.asm_header = linker.get_asm_header();
	output.c_header = linker.get_c_header();
	output.song_count = linker.get_seq_count();
	return output;
}

void write_mdslink_output(const MdslinkOutput &output, const MdslinkPaths &paths)
{
	if (!paths.seq.empty())
	{
		std::cout << "writing " << paths.seq << " ...\n";
		write_binary_file(paths.seq, output.seq_data);
	}
	if (!paths.pcm.empty())
	{
		std::cout << "writing " << paths.pcm << " ...\n";
		write_binary_file(paths.pcm, output.pcm_data);
		std::cout << output.statistics;
	}
	write_header(paths.asm_header, output.asm_header);
	write_header(paths.c_header, output.c_header);
}

std::string format_mdslink_summary(const MdslinkOutput &output)
{
	const size_t seq = output.seq_data.size();
	const size_t pcm = output.pcm_data.size();
	return stringf("mdslink  %8zu bytes\n", seq + pcm)
			+ stringf("  songs   %8u\n", output.song_count)
			+ stringf("  seq     %8zu bytes  (mdsseq.bin)\n", seq)
			+ stringf("  pcm     %8zu bytes  (mdspcm.bin)", pcm);
}

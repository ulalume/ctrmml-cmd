#include "common/binary_file.h"

#include <cstdio>
#include <fstream>
#include <stdexcept>

void write_binary_file(const std::string &path, const std::vector<uint8_t> &bytes)
{
	std::ofstream out(path, std::ios::binary | std::ios::trunc);
	if (!out)
		throw std::runtime_error("failed to open output file: " + path);
	out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	out.close();
	if (!out)
	{
		std::remove(path.c_str());
		throw std::runtime_error("failed to write output file: " + path);
	}
}

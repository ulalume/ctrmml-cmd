#include "export/rom_builder.h"

#include <algorithm>
#include <array>
#include <optional>
#include <sstream>
#include <stdexcept>

#include "common/binary_file.h"
#include "export/mdslink_tool.h"
#include "export/template_rom_data.h"
#include "stringf.h"

namespace
{
	constexpr size_t kHeaderChecksum = 0x18e;
	constexpr size_t kHeaderRomEnd = 0x1a4;
	constexpr size_t kHeaderEnd = 0x200;
	constexpr size_t kMaxRomSize = 0x400000;
	constexpr size_t kPcmAlignment = 0x8000;
	constexpr uint32_t kLeaAbsoluteLongA2 = 0x45f9;

	uint32_t read_be(const std::vector<uint8_t> &bytes, size_t offset, int size)
	{
		uint32_t value = 0;
		for (int i = 0; i < size; ++i)
			value = (value << 8) | bytes.at(offset + i);
		return value;
	}

	void write_be(std::vector<uint8_t> &bytes, size_t offset, int size, uint32_t value)
	{
		for (int i = size; i-- > 0; value >>= 8)
			bytes.at(offset + i) = static_cast<uint8_t>(value);
	}

	//! The four words after a marker in the template ROM.
	std::array<uint32_t, 4> read_marker(const std::vector<uint8_t> &rom, const std::string &marker)
	{
		const auto found = std::search(rom.begin(), rom.end(), marker.begin(), marker.end());
		if (found == rom.end())
			throw std::runtime_error("template marker " + marker + " not found. "
					"Use a marker-enabled template ROM built from the updated MDSDRV.");
		const size_t offset = found - rom.begin() + marker.size();
		return {read_be(rom, offset, 4), read_be(rom, offset + 4, 4),
				read_be(rom, offset + 8, 4), read_be(rom, offset + 12, 4)};
	}

	//! Points the only `lea address, a2` before `end` at another address.
	void patch_pcm_address(std::vector<uint8_t> &rom, size_t end, uint32_t from, uint32_t to)
	{
		std::vector<size_t> matches;
		for (size_t i = 0; i + 6 <= end; ++i)
		{
			if (read_be(rom, i, 2) == kLeaAbsoluteLongA2 && read_be(rom, i + 2, 4) == from)
				matches.push_back(i);
		}
		if (matches.size() != 1)
			throw std::runtime_error("failed to locate unique MDSPCM absolute address reference in template ROM");
		write_be(rom, matches.front() + 2, 4, to);
	}

	//! The song numbers of a group in the header that MDSDRV_Linker writes. It
	//! has a line for the first number, one per song and one for the last
	//! number, so the group ends where a number repeats. The name of that last
	//! line depends on the names of the songs.
	std::optional<IdRange> find_group(const std::string &asm_header, const std::string &group)
	{
		std::istringstream in(asm_header);
		std::string name, equals;
		uint16_t id = 0;
		while (in >> name >> equals >> id)
		{
			if (name != group + "_MIN")
				continue;
			IdRange range{id, id};
			in >> name >> equals >> id;
			while (in >> name >> equals >> id && id != range.max)
				range.max = id;
			return range;
		}
		return std::nullopt;
	}

	uint16_t checksum(const std::vector<uint8_t> &rom)
	{
		uint16_t sum = 0;
		for (size_t i = kHeaderEnd; i < rom.size(); i += 2)
			sum += read_be(rom, i, 2);
		return sum;
	}

	std::string format_region(const char *name, size_t size, uint32_t start)
	{
		const uint32_t end = size > 0 ? static_cast<uint32_t>(start + size - 1) : start;
		return stringf("  %-8s%8zu bytes  [0x%05x-0x%05x]\n", name, size, start, end);
	}

	std::string format_ids(const char *name, IdRange ids)
	{
		if (ids.max == 0 || ids.min > ids.max)
			return stringf("%s none", name);
		return stringf("%s %d..%d", name, ids.min, ids.max);
	}
}

RomSummary build_rom(const std::vector<std::string> &inputs, const std::string &out_path, const TextFiles &texts)
{
	std::vector<uint8_t> rom(ctrmml_embedded::kTemplateRomData,
			ctrmml_embedded::kTemplateRomData + ctrmml_embedded::kTemplateRomSize);
	const auto [seq_offset, seq_slot_size, template_pcm_offset, pcm_slot_size] = read_marker(rom, "CTRMROM0");
	const auto [bgm_min_offset, bgm_max_offset, se_min_offset, se_max_offset] = read_marker(rom, "CTRMCFG0");

	const MdslinkOutput linked = link_songs(inputs, texts);
	RomSummary summary;
	summary.seq_size = linked.seq_data.size();
	summary.pcm_size = linked.pcm_data.size();
	summary.seq_offset = seq_offset;
	summary.pcm_offset = static_cast<uint32_t>(
			(seq_offset + summary.seq_size + kPcmAlignment - 1) / kPcmAlignment * kPcmAlignment);

	const auto bgm = find_group(linked.asm_header, "BGM");
	const auto se = find_group(linked.asm_header, "SE");
	const uint16_t bgm_max = bgm ? bgm->max : se ? se->min - 1 : 0;
	summary.bgm = bgm.value_or(IdRange{static_cast<uint16_t>(bgm_max > 0 ? 1 : 0), bgm_max});
	summary.se = se.value_or(IdRange{static_cast<uint16_t>(bgm_max + 1), bgm_max});
	write_be(rom, bgm_min_offset, 2, summary.bgm.min);
	write_be(rom, bgm_max_offset, 2, summary.bgm.max);
	write_be(rom, se_min_offset, 2, summary.se.min);
	write_be(rom, se_max_offset, 2, summary.se.max);
	if (summary.pcm_offset != template_pcm_offset)
		patch_pcm_address(rom, seq_offset, template_pcm_offset, summary.pcm_offset);

	rom.resize(seq_offset);
	rom.insert(rom.end(), linked.seq_data.begin(), linked.seq_data.end());
	rom.resize(summary.pcm_offset);
	rom.insert(rom.end(), linked.pcm_data.begin(), linked.pcm_data.end());
	rom.resize(rom.size() + rom.size() % 2);
	if (rom.size() > kMaxRomSize)
		throw std::runtime_error("output ROM exceeds maximum size (" + std::to_string(rom.size()) + " > "
				+ std::to_string(kMaxRomSize) + ")");
	write_be(rom, kHeaderRomEnd, 4, static_cast<uint32_t>(rom.size() - 1));
	write_be(rom, kHeaderChecksum, 2, checksum(rom));

	if (!out_path.empty())
		write_binary_file(out_path, rom);
	summary.rom_size = rom.size();
	return summary;
}

std::string format_rom_summary(const RomSummary &summary)
{
	const double percent = 100.0 * static_cast<double>(summary.rom_size) / static_cast<double>(kMaxRomSize);
	return stringf("rom      %8zu / %zu bytes (%.2f%%)\n", summary.rom_size, kMaxRomSize, percent)
			+ format_region("driver", summary.seq_offset, 0)
			+ format_region("seq", summary.seq_size, summary.seq_offset)
			+ format_region("pcm", summary.pcm_size, summary.pcm_offset)
			+ "  ids     " + format_ids("BGM", summary.bgm) + ", " + format_ids("SE", summary.se);
}

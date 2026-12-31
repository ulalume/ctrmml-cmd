#include "cli/play_frames.h"

#include <charconv>
#include <iostream>
#include <string_view>
#include <system_error>
#include <utility>

#include "cli/cli_options.h"

namespace
{
	std::optional<std::string> read_text(std::istream &in, uint32_t size)
	{
		std::string text(size, '\0');
		if (!in.read(text.data(), static_cast<std::streamsize>(size)))
		{
			std::cerr << "hot-reload: stdin closed mid-frame (expected " << size
								<< " bytes, got " << in.gcount() << ")\n";
			return std::nullopt;
		}
		if (in.peek() == '\n')
			in.get();
		return text;
	}

	bool parse_decimal(std::string_view text, uint32_t &out)
	{
		const char *const end = text.data() + text.size();
		const auto result = std::from_chars(text.data(), end, out);
		return result.ec == std::errc() && result.ptr == end;
	}

	std::optional<ChipMute> parse_mute(std::string_view arguments)
	{
		const size_t space = arguments.find(' ');
		uint32_t chip_id = 0;
		uint32_t mask = 0;
		if (space == std::string_view::npos || !parse_decimal(arguments.substr(0, space), chip_id)
				|| !parse_decimal(arguments.substr(space + 1), mask))
			return std::nullopt;
		return ChipMute{static_cast<int>(chip_id), mask};
	}
}

std::optional<PlayFrame> read_play_frame(std::istream &in)
{
	const std::string update = "UPDATE ";
	const std::string mute = "MUTE ";
	std::string header;
	if (!std::getline(in, header))
		return std::nullopt;
	if (!header.empty() && header.back() == '\r')
		header.pop_back();
	if (header == "END")
		return std::nullopt;
	if (header.rfind(mute, 0) == 0)
	{
		if (const auto frame = parse_mute(std::string_view(header).substr(mute.size())))
			return *frame;
		std::cerr << "hot-reload: bad chip id or mask in `" << header << "`\n";
		return std::nullopt;
	}
	if (header.rfind(update, 0) != 0)
	{
		std::cerr << "hot-reload: expected `UPDATE <bytes>`, got `" << header << "`\n";
		return std::nullopt;
	}
	uint32_t size = 0;
	if (!parse_uint(header.substr(update.size()), size))
	{
		std::cerr << "hot-reload: bad byte count in `" << header << "`\n";
		return std::nullopt;
	}
	return read_text(in, size);
}

void PlayChanges::add(PlayFrame frame)
{
	if (const ChipMute *mute = std::get_if<ChipMute>(&frame))
		mute_masks[mute->chip_id] = mute->mask;
	else
		text = std::get<std::string>(std::move(frame));
}

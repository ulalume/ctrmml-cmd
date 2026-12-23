#include "cursor_instrument.h"

#include <algorithm>
#include <cstdlib>

#include "input.h"
#include "stringf.h"

namespace
{
	constexpr int kDefaultOctave = 5;

	// The byte of an FM instrument that an YM2612 register of channel 1 sets,
	// with the addresses of MDSDRV for TL (0xfc-0xff). Both have the operators
	// in the order 1, 3, 2, 4.
	int fm_register_index(uint8_t reg)
	{
		if (reg >= 0xfc)
			return 24 + (reg - 0xfc);
		if (reg == 0xb0)
			return 28;
		const int row = reg >> 4;
		if ((row != 0x3 && (row < 0x5 || row > 0x9)) || (reg & 0x0f) > 0x0c)
			return -1;
		return (row == 0x3 ? 0 : (row - 0x4) * 4) + ((reg >> 2) & 3);
	}

	void apply_register_command(const Tag &command, InstrumentData &instrument)
	{
		const uint8_t reg = MDSDRV_get_register(command[0]);
		const int index = reg == 0 ? -1 : fm_register_index(reg);
		if (instrument.type != MDSDRV_Data::INS_FM || index < 0
				|| static_cast<size_t>(index) >= instrument.bytes.size())
			return;
		uint8_t &byte = instrument.bytes[index];
		const int value = static_cast<int>(std::strtol(command[1].c_str(), nullptr, 0));
		const bool relative = reg >= 0xfc && (command[1][0] == '+' || command[1][0] == '-');
		byte = static_cast<uint8_t>(relative ? std::clamp(byte + value, 0, 127) : value);
	}

	// The track with the last event before or at the cursor, or the first
	// track on the line. A line like `ABC {c/e/g}` has events of several.
	int find_track(Song &song, const LineTrackPositionMap &line_tracks, int line, int col)
	{
		int found = -1;
		int nearest_col = -1;
		for (const auto &[track_id, event_count] : line_tracks)
		{
			if (found < 0)
				found = track_id;
			Track &track = song.get_track(track_id);
			for (unsigned long i = 0; i < event_count; ++i)
			{
				const auto &ref = track.get_event(i).reference;
				if (ref && static_cast<int>(ref->get_line()) == line
						&& static_cast<int>(ref->get_column()) <= col
						&& static_cast<int>(ref->get_column()) > nearest_col)
				{
					nearest_col = ref->get_column();
					found = track_id;
				}
			}
		}
		return found;
	}
}

std::optional<InstrumentData> find_instrument(const MDSDRV_Data &data, uint16_t id)
{
	const auto type = data.get_ins_type_map().find(id);
	if (type == data.get_ins_type_map().end())
		return std::nullopt;
	InstrumentData instrument;
	instrument.type = type->second;
	const auto &envelopes = data.get_envelope_map_view();
	const auto envelope = envelopes.find(id);
	if (envelope != envelopes.end() && envelope->second >= 0
			&& static_cast<size_t>(envelope->second) < data.get_data_bank().size())
		instrument.bytes = data.get_data_bank()[envelope->second];
	return instrument;
}

std::optional<CursorInstrument> find_cursor_instrument(
		Song &song,
		const CompileLineMap &lines,
		const MDSDRV_Data &data,
		uint32_t cursor_line,
		uint32_t cursor_col)
{
	const int line = static_cast<int>(cursor_line);
	const int col = static_cast<int>(cursor_col);
	const auto line_tracks = lines.find(line);
	const int track_id = line_tracks == lines.end() ? -1 : find_track(song, line_tracks->second, line, col);
	if (track_id < 0)
		return std::nullopt;

	CursorInstrument result;
	result.track_id = track_id;
	result.octave = kDefaultOctave;
	// A macro starts with the instrument of its caller, which is not known here.
	auto instrument = track_id < kChannelTrackCount ? find_instrument(data, 0) : std::nullopt;
	Track &track = song.get_track(track_id);
	for (unsigned long i = 0; i < track.get_event_count(); ++i)
	{
		const Event &event = track.get_event(i);
		const auto &ref = event.reference;
		if (!ref || static_cast<int>(ref->get_line()) > line
				|| (static_cast<int>(ref->get_line()) == line && static_cast<int>(ref->get_column()) >= col))
			continue;
		if (event.type == Event::NOTE)
		{
			result.octave = event.param >= 0 ? event.param / 12 : kDefaultOctave;
		}
		else if (event.type == Event::INS)
		{
			result.instrument_id = static_cast<uint16_t>(event.param);
			instrument = find_instrument(data, result.instrument_id);
		}
		else if (event.type == Event::PLATFORM)
		{
			const Tag &command = song.get_platform_command(event.param);
			if (command.size() < 2)
				continue;
			if (iequal(command[0], "fm3"))
				result.fm3_flags = 0x80 | ((std::strtol(command[1].c_str(), nullptr, 2) ^ 0x0f) & 0x0f);
			else if (instrument)
				apply_register_command(command, *instrument);
		}
	}
	if (!instrument)
		return std::nullopt;
	result.instrument = std::move(*instrument);
	return result;
}

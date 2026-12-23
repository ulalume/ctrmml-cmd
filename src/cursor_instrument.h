#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "highlight_tracker.h"
#include "platform/mdsdrv.h"
#include "song.h"

//! An instrument as MDSDRV stores it.
struct InstrumentData
{
	MDSDRV_Data::InstrumentType type = MDSDRV_Data::INS_UNDEFINED;
	std::vector<uint8_t> bytes;
};

//! The state of a channel or a macro track at a position in the source.
struct CursorInstrument
{
	int track_id = 0;
	uint16_t instrument_id = 0;
	InstrumentData instrument; //!< With the FM registers that the song wrote after `@`.
	std::optional<int> fm3_flags; //!< 0x80 and the operators that `fm3` leaves out.
	int octave = 0; //!< Of the last note, or that of MML o6 before any.
};

std::optional<InstrumentData> find_instrument(const MDSDRV_Data &data, uint16_t id);

//! The state of the track whose last event before the cursor is nearest to it.
//! Empty if no track or no known instrument is there, as in a macro before its
//! first `@`. `line` and `col` are 0-based.
std::optional<CursorInstrument> find_cursor_instrument(
		Song &song,
		const CompileLineMap &lines,
		const MDSDRV_Data &data,
		uint32_t line,
		uint32_t col);

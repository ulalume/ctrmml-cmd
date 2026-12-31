#pragma once

#include <cstdint>
#include <istream>
#include <map>
#include <optional>
#include <string>
#include <variant>

struct ChipMute
{
	int chip_id;
	uint32_t mask;
};

//! A frame on stdin: the MML of a version of the song, or a mute.
using PlayFrame = std::variant<std::string, ChipMute>;

//! With --hot-reload, stdin carries frames:
//!   `UPDATE <bytes>\n`, that many bytes of MML and an optional `\n`
//!   `MUTE <chip id> <mask>\n`, as for VgmAudioRenderer::set_mute_mask()
//! `END\n` or the end of the input ends them, and so does a malformed frame,
//! which is reported on stderr.
std::optional<PlayFrame> read_play_frame(std::istream &in);

//! What the frames that were read ask for.
struct PlayChanges
{
	std::optional<std::string> text;    //!< The last version of the song.
	std::map<int, uint32_t> mute_masks; //!< The last mask of each chip.

	void add(PlayFrame frame);
};

#pragma once

#include <string>
#include <vector>

#include "check.h"
#include "song.h"

namespace ctrmml_cmd
{
	//! Warnings for events of the channels, also inside the macros they call,
	//! that the player or MDSDRV does not support: panning and LFO on PSG
	//! channels, then notes outside the range of a ROM.
	std::vector<CheckMessage> check_tracks(Song &song, const std::string &path);
}

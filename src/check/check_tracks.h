#pragma once

#include <string>

#include "check/check.h"
#include "song.h"

namespace ctrmml_cmd
{
	//! Adds the problems of the channels and of the macros they call to a
	//! report: errors for commands without all of their values, and warnings for
	//! panning and LFO on PSG channels and for notes outside the range of a ROM.
	void check_tracks(Song &song, const std::string &path, CheckReport &report);
}

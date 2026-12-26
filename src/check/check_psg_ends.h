#pragma once

#include <string>

#include "check/check.h"
#include "song.h"

namespace ctrmml_cmd
{
	//! Warns about the notes of the PSG channels that sound for one frame only,
	//! as their envelope is a single value without `/`. The instruments must be
	//! valid. Drum mode notes are not checked.
	void check_psg_ends(Song &song, const std::string &path, CheckReport &report);
}

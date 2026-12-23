#pragma once

#include <string>
#include <vector>

#include "check.h"
#include "mml_compile.h"
#include "song.h"

namespace ctrmml_cmd
{
	//! The errors that ctrmml finds in the `@` instruments when it loads the
	//! song, all of them and with their positions in the source.
	std::vector<CheckMessage> check_instruments(Song &song, const MmlSource &source, const std::string &path);
}

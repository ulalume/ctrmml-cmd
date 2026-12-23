#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>

#include "song.h"
#include "track.h"

#include "song/highlight_tracker.h"

//! MML to compile and where it comes from.
struct MmlSource
{
	std::optional<std::string> text; //!< Empty if the file could not be read.
	std::string base_dir;            //!< The directory of its samples.
	std::string name;                //!< What error messages call it.
};

MmlSource mml_file(const std::string &path);

//! A song and the tables that map its ticks to source positions.
struct CompiledSong
{
	std::shared_ptr<Song> song;
	std::map<int, TrackInfo> tracks;
	CompileLineMap lines;
};

//! Throws a std::runtime_error with the position, the line and a caret on an
//! error in the MML.
CompiledSong compile_mml(const MmlSource &source);

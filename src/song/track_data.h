#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "song/mml_compile.h"

//! The compiled song as numbers: its ppqn and the number of tracks, then for
//! each track
//!   id, length, loop start, loop length, number of events
//! and for each of its events
//!   tick, note, on time, volume, transpose, instrument, line, col
//! The line and column are 0-based and those of its note or macro call in the
//! track itself, or -1.
std::vector<int32_t> track_data(const CompiledSong &compiled);

//! The same as a JSON object. An event is an array of its numbers.
std::string track_data_json(const CompiledSong &compiled);

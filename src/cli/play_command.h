#pragma once

#include "cli/cli_options.h"

//! Plays a song until it ends or another process runs run_stop().
int run_play(const CliArgs &args);
int run_stop(const CliArgs &args);

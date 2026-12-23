#pragma once

#include <cstdint>
#include <string>
#include <vector>

//! Writes `bytes` to `path`, replacing the file. On failure removes what was
//! written and throws a std::runtime_error.
void write_binary_file(const std::string &path, const std::vector<uint8_t> &bytes);

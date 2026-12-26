#pragma once

#include <filesystem>
#include <string>

// ONNX Runtime takes wide paths on Windows and narrow ones elsewhere, which is
// what std::filesystem::path::c_str() returns on each.
inline std::filesystem::path ortPath(const std::string &utf8)
{
	return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

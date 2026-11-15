#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

enum class DdsFormat { BC1, BC2, BC3, BC5 };
struct DdsMip { unsigned width=0,height=0; size_t offset=0,bytes=0; };
struct DdsImage { DdsFormat format=DdsFormat::BC1; std::vector<DdsMip> mips; };
// Validates the entire file before the caller makes any GL allocation.
bool parseDds(const std::vector<unsigned char>& bytes,DdsImage& image,std::string& error);

#pragma once
#include "aot.hpp"
namespace ff {
namespace fs = std::filesystem;
struct Image {
    fs::path source;
    std::vector<Module> modules;
};
bool readImage(const fs::path& exe, Image& image);
void generate(const fs::path& loader, const fs::path& source, const fs::path& dest);
void report(const Module& m);
void verifyImage(const Image& image);
} // namespace ff

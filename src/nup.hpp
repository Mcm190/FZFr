#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace ff {

using Digest = std::array<std::uint8_t, 32>;
Digest sha256(const std::uint8_t* data, std::size_t size);

struct Entry {
    std::string path;  // Relative archive path, e.g. "exefs/main"
    std::uint64_t size;
    std::uint64_t offset;
    std::uint64_t stored;
    Digest digest;
    bool compressed;
};

// Read-only view of a Fast Fusion v0 NUP. Only the directory and hashes
// are resident. Each read opens an independent stream, safe for worker threads.
class Nup {
public:
    explicit Nup(const std::filesystem::path& source);
    const std::vector<Entry>& files() const { return entries_; }
    const Entry& lookup(const std::string& path) const;
    std::vector<std::uint8_t> read(const std::string& path) const;
    // Decodes and verifies the whole file while retaining only the requested range.
    std::vector<std::uint8_t> readRange(const std::string& path,
                                        std::uint64_t offset, std::size_t size) const;

private:
    std::filesystem::path source_;
    std::vector<Entry> entries_;
    std::unordered_map<std::string, std::size_t> index_;
};

} // namespace ff

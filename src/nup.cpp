#include "nup.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <memory>
#include <stdexcept>

#include <zstd.h>

namespace ff {
namespace {

using namespace std;

void require(bool ok, const string& message) {
    if (!ok) throw runtime_error("NUP: " + message);
}

// SHA-256 (FIPS 180-4). Keep the package reader independent of the host's
// crypto libraries and consume large members in bounded blocks.
constexpr uint32_t rotate(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32 - n));
}

class Sha256 {
    array<uint32_t, 8> state_{
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    uint64_t bytes_ = 0;
    uint8_t pending_[64]{};

    void block(const uint8_t* data) {
        static constexpr uint32_t k[] = {
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
            0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
            0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
            0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
            0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
        };
        uint32_t w[64];
        for (unsigned i = 0; i < 16; ++i) {
            const auto* p = data + 4 * i;
            w[i] = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
        }
        for (unsigned i = 16; i < 64; ++i) {
            uint32_t x = w[i - 15], y = w[i - 2];
            w[i] = w[i - 16] + (rotate(x, 7) ^ rotate(x, 18) ^ (x >> 3)) +
                   w[i - 7] + (rotate(y, 17) ^ rotate(y, 19) ^ (y >> 10));
        }
        auto [a,b,c,d,e,f,g,h] = state_;
        for (unsigned i = 0; i < 64; ++i) {
            uint32_t t1 = h + (rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25)) +
                          ((e & f) ^ (~e & g)) + k[i] + w[i];
            uint32_t t2 = (rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22)) +
                          ((a & b) ^ (a & c) ^ (b & c));
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
        state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
    }

public:
    void update(const uint8_t* data, size_t size) {
        size_t used = bytes_ % 64;
        bytes_ += size;
        if (used && size) {
            size_t take = min(size, 64 - used);
            memcpy(pending_ + used, data, take);
            data += take;
            size -= take;
            if (used + take == 64) block(pending_);
        }
        while (size >= 64) {
            block(data);
            data += 64;
            size -= 64;
        }
        if (size) memcpy(pending_, data, size);
    }

    Digest finish() {
        uint8_t padding[72]{0x80};
        size_t length = 64 - bytes_ % 64;
        if (length < 9) length += 64;
        for (unsigned i = 0; i < 8; ++i)
            padding[length - 1 - i] = uint8_t((8 * bytes_) >> (8 * i));
        update(padding, length);
        Digest out{};
        for (unsigned i = 0; i < 32; ++i)
            out[i] = uint8_t(state_[i / 4] >> (24 - 8 * (i % 4)));
        return out;
    }
};

uint32_t u32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

uint64_t u64(const uint8_t* p) {
    return u32(p) | uint64_t(u32(p + 4)) << 32;
}

void readExact(ifstream& stream, uint8_t* buffer, size_t size) {
    if (!stream.read(reinterpret_cast<char*>(buffer), static_cast<streamsize>(size)))
        throw runtime_error("NUP: short read or I/O error");
}

} // namespace

Digest sha256(const std::uint8_t* data, std::size_t size) {
    Sha256 hash;
    hash.update(data, size);
    return hash.finish();
}

Nup::Nup(const std::filesystem::path& source) : source_(std::filesystem::absolute(source)) {
    using namespace std;
    ifstream in(source_, ios::binary);
    require(in.good(), "cannot open game package");
    const uint64_t length = filesystem::file_size(source_);
    uint8_t head[128];
    readExact(in, head, sizeof head);
    require(memcmp(head, "NUP\1", 4) == 0 && u32(head + 4) == 0x10080 &&
            u64(head + 8) == sizeof head, "unsupported header, expected NUP v1");
    require(u64(head + 64) == length, "package length mismatch");
    const uint64_t tocSize = u64(head + 16), payload = u64(head + 56);
    require(tocSize >= 112 && tocSize <= (16u << 20) &&
            payload >= sizeof head + tocSize && payload <= length, "bad TOC bounds");
    vector<uint8_t> toc(tocSize);
    readExact(in, toc.data(), toc.size());
    const auto* t = toc.data();
    auto digest = sha256(t, toc.size());
    require(equal(digest.begin(), digest.end(), head + 24), "TOC SHA-256 mismatch");
    require(memcmp(t, "TOC\1", 4) == 0 && u32(t + 4) == 1, "unsupported TOC");
    require(u64(t + 48) == 0x040041E0212AE000ULL && u32(t + 56) == 0,
            "expected Fast Fusion v0 (040041E0212AE000)");

    // Fixed records, followed by shared child IDs and a packed name pool.
    // Folder IDs precede file IDs. The root has ID zero and no parent.
    const uint64_t dirs = u64(t + 8), count = u64(t + 16);
    const uint64_t names = u64(t + 24), nameBytes = u64(t + 32);
    require(dirs > 0 && dirs <= 4096 && count > 0 && count <= 65536, "bad entry counts");
    const uint64_t nodes = dirs + count;
    const uint64_t fileTable = 112 + 24 * dirs;
    const uint64_t children = fileTable + 80 * count;
    require(children + 4 * (nodes - 1) <= names && names <= tocSize &&
            nameBytes <= tocSize - names, "bad TOC layout");
    require(u64(t + 80) <= length && u64(t + 80) >= payload, "bad data boundary");

    vector<uint32_t> parent(nodes, UINT32_MAX);
    vector<string> paths(nodes);
    for (uint32_t i = 0; i < dirs; ++i) {
        const auto* d = t + 112 + 24 * i;
        uint64_t start = u32(d + 8), num = u32(d + 12);
        require(start + num <= nodes - 1, "bad child list");
        for (uint64_t j = start; j < start + num; ++j) {
            const auto id = u32(t + children + 4 * j);
            require(id > 0 && id < nodes && parent[id] == UINT32_MAX, "bad child ID");
            parent[id] = i;
        }
    }
    entries_.reserve(count);
    index_.reserve(count);
    for (uint32_t i = 1; i < nodes; ++i) {
        const auto* r = i < dirs ? t + 112 + 24 * i : t + fileTable + 80 * (i - dirs);
        uint64_t start = u32(r), num = u32(r + 4);
        require(parent[i] < i && num && num <= 255 && start + num <= nameBytes,
                "bad parent or name location");
        string name(reinterpret_cast<const char*>(t + names + start), num);
        require(name != "." && name != ".." && name.find_first_of("/\\:") == string::npos &&
                name.find('\0') == string::npos, "bad path component");
        auto& path = paths[i];
        if (parent[i]) path = paths[parent[i]] + "/";
        path += name;
        require(path.size() <= 1024, "path too long");
        if (i < dirs) continue;

        Entry e{path, u64(r + 8), u64(r + 16), u64(r + 24), {}, r[64] == 1};
        copy_n(r + 32, 32, e.digest.begin());
        require(u32(r + 64) <= 1 && (e.compressed || e.size == e.stored),
                "unsupported storage mode for " + path);
        require(e.size <= (128u << 20) && e.stored <= (128u << 20) && e.offset >= payload &&
                e.offset <= u64(t + 80) && e.stored <= u64(t + 80) - e.offset,
                "bad storage range for " + path);
        require(index_.emplace(path, entries_.size()).second, "duplicate path");
        entries_.push_back(std::move(e));
    }
    for (const auto* name : {"exefs/main", "exefs/rtld", "exefs/sdk", "exefs/subsdk0",
                             "exefs/subsdk1", "exefs/main.npdm"})
        lookup(name);
}

const Entry& Nup::lookup(const std::string& path) const {
    auto it = index_.find(path);
    require(it != index_.end(), "missing file " + path);
    return entries_[it->second];
}

std::vector<std::uint8_t> Nup::read(const std::string& path) const {
    return readRange(path, 0, lookup(path).size);
}

std::vector<std::uint8_t> Nup::readRange(const std::string& path, std::uint64_t offset,
                                         std::size_t size) const {
    using namespace std;
    const Entry& e = lookup(path);
    require(offset <= e.size && size <= e.size - offset, "read past end of " + path);
    ifstream in(source_, ios::binary);
    require(in.seekg(static_cast<streamoff>(e.offset)).good(), "cannot seek to " + path);
    vector<uint8_t> result(size), input(ZSTD_DStreamInSize());
    uint64_t decoded = 0;
    Sha256 hash;
    auto consume = [&](const uint8_t* p, size_t n) {
        require(n <= e.size - decoded, "oversized member " + path);
        hash.update(p, n);
        auto begin = max(offset, decoded), end = min(offset + size, decoded + n);
        if (begin < end) memcpy(result.data() + (begin - offset), p + (begin - decoded), end - begin);
        decoded += n;
    };
    unique_ptr<ZSTD_DStream, decltype(&ZSTD_freeDStream)> decoder(nullptr, ZSTD_freeDStream);
    vector<uint8_t> output;
    size_t remaining = 0;
    if (e.compressed) {
        decoder.reset(ZSTD_createDStream());
        require(decoder && !ZSTD_isError(ZSTD_initDStream(decoder.get())), "cannot start Zstandard");
        output.resize(ZSTD_DStreamOutSize());
        remaining = 1;
    }
    for (uint64_t left = e.stored; left;) {
        size_t n = min<uint64_t>(input.size(), left);
        readExact(in, input.data(), n);
        left -= n;
        if (!e.compressed) {
            consume(input.data(), n);
            continue;
        }
        ZSTD_inBuffer src{input.data(), n, 0};
        while (src.pos < n) {
            require(remaining != 0, "trailing frame data in " + path);
            ZSTD_outBuffer dst{output.data(), output.size(), 0};
            remaining = ZSTD_decompressStream(decoder.get(), &dst, &src);
            require(!ZSTD_isError(remaining), "invalid Zstandard frame in " + path);
            consume(output.data(), dst.pos);
        }
    }
    require(remaining == 0 && decoded == e.size, "incomplete member " + path);
    require(hash.finish() == e.digest, "SHA-256 mismatch for " + path);
    return result;
}

} // namespace ff

#include "image.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace ff {
using namespace std;
namespace {
constexpr char magic[8] = {'F','Z','F','R','A','O','T',1};
struct Footer {
    Digest hash;
    uint64_t size;
    char tag[8];
};
static_assert(sizeof(Footer)==48);
void require(bool ok, const char* why) {
    if (!ok) throw runtime_error(why);
}
struct Writer {
    Bytes data;
    template<class V> void put(const V& v) {
        auto bytes = v.size()*sizeof(*v.data());
        require(bytes < 512u<<20, "Field too large");
        uint32_t count = uint32_t(v.size());
        auto old = data.size();
        data.resize(old + 4 + bytes);
        memcpy(data.data()+old, &count, 4);
        if (bytes) memcpy(data.data()+old+4, v.data(), bytes);
    }
};
struct Reader {
    const Bytes& data;
    size_t pos{};
    template<class V> void get(V& v) {
        require(data.size()-pos >= 4, "Truncated field");
        uint32_t count;
        memcpy(&count, data.data()+pos, 4);
        pos += 4;
        size_t bytes = count*sizeof(*v.data());
        require(bytes > 0 && bytes <= data.size()-pos, "Invalid field size");
        v.resize(count);
        memcpy(v.data(), data.data()+pos, bytes);
        pos += bytes;
    }
};
}
void report(const Module& m) {
    cout << m.name << "   " << m.translated << "/" << m.text.size()
         << " text words translated, " << m.blocks.size() << " native blocks, "
         << m.code.size() << " x86-64 bytes" << endl;
}

bool readImage(const fs::path& exe, Image& image) {
    ifstream in(exe, ios::binary);
    in.exceptions(ios::badbit | ios::failbit);
    Footer f;
    in.seekg(-streamoff(sizeof f), ios::end);
    in.read(reinterpret_cast<char*>(&f), sizeof f);
    if (memcmp(f.tag, magic, 8)) return false;
    require(f.size < 512u<<20 && f.size <= fs::file_size(exe)-sizeof f, "Invalid image size");
    Bytes data(f.size);
    in.seekg(-streamoff(f.size+sizeof f), ios::end);
    in.read(reinterpret_cast<char*>(data.data()), data.size());
    require(sha256(data.data(),data.size()) == f.hash, "Native image SHA-256 mismatch");
    Reader rd{data};
    string path;
    rd.get(path);
    image.source = fs::u8path(path);
    for (auto name : names) {
        Module m;
        m.name = name;
        Bytes hash;
        rd.get(hash);
        require(hash.size()==32, "Invalid module hash");
        copy(hash.begin(),hash.end(),m.digest.begin());
        rd.get(m.text); rd.get(m.blocks); rd.get(m.code);
        size_t end = 0, offset = 0;
        for (auto b : m.blocks) {
            require(b.count && b.count <= 64 && b.pc%4==0 && b.pc/4 >= end &&
                    b.pc/4 + b.count <= m.text.size() && b.offset >= offset &&
                    b.offset < m.code.size(), "Invalid block table");
            end = b.pc/4 + b.count;
            offset = b.offset+1;
            m.translated += b.count;
        }
        image.modules.push_back(move(m));
    }
    require(rd.pos==data.size(), "Trailing image data");
    return true;
}

void generate(const fs::path& loader, const fs::path& source, const fs::path& dest) {
    require(!fs::exists(dest), "Output already exists. Choose a different file with -o.");
    Nup pkg(source);
    pkg.read("exefs/main.npdm");
    cout << "Fast Fusion v0   " << pkg.files().size() << " package files" << endl;
    Writer wr;
    wr.data.reserve(160u<<20);
    wr.put(fs::absolute(source).u8string());
    for (auto name : names) {
        auto m = loadModule(pkg, name);
        report(m);
        wr.put(m.digest); wr.put(m.text); wr.put(m.blocks); wr.put(m.code);
    }
    Footer f{sha256(wr.data.data(),wr.data.size()),wr.data.size(),{}};
    memcpy(f.tag,magic,8);
    auto temp = dest;
    temp += ".building";
    require(fs::copy_file(loader, temp, fs::copy_options::none), "Cannot stage executable");
    try {
        ofstream out(temp, ios::binary | ios::app);
        out.exceptions(ios::badbit | ios::failbit);
        out.write(reinterpret_cast<const char*>(wr.data.data()),wr.data.size());
        out.write(reinterpret_cast<const char*>(&f), sizeof f);
        out.close();
        fs::permissions(temp,fs::perms::owner_exec | fs::perms::owner_read | fs::perms::owner_write);
        require(!fs::exists(dest), "Output appeared while compiling");
        fs::rename(temp,dest);
    } catch (...) {
        error_code ec;
        fs::remove(temp,ec);
        throw;
    }
    cout << "Created " << fs::absolute(dest).u8string() << endl;
}

void verifyImage(const Image& image) {
    Nup pkg(image.source);
    for (auto& m : image.modules) {
        require(pkg.lookup("exefs/" + m.name).digest == m.digest, "Source module changed");
        report(m);
    }
    const auto& rtld = image.modules.front();
    require(rtld.blocks.front().pc == 0 && (rtld.text.front() >> 26) == 5, "Unexpected rtld entry");
    State s;
    Executable code(rtld.code);
    code.entry(rtld.blocks.front().offset)(&s,0x8000000,nullptr);
    const uint32_t offset = (rtld.text.front() & 0x03ffffffu) * 4;
    require(offset < rtld.text.size()*4 && s.pc == 0x8000000 + offset, "Translated rtld entry failed");
    cout << "Native rtld entry reached guest PC +0x" << hex << offset << dec << endl;
}
} // namespace ff

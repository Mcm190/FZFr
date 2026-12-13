#pragma once
#include "nup.hpp"
#include <memory>

namespace ff {
using Bytes = std::vector<uint8_t>;
using Words = std::vector<uint32_t>;
constexpr const char* names[] = {"rtld", "main", "subsdk0", "subsdk1", "sdk"};

// Shared with the runtime adapter. Register 31 holds SP. Most instructions
// instead use the zero register for operand 31, handled at translation time.
struct State {
    uint64_t x[32]{};
    uint64_t pc{};
    uint32_t nzcv{};  // Dynarmic x64 layout: N,Z,C,V at bits 15,14,8,0.
    uint32_t reserved[5]{};
    std::array<std::array<uint64_t,2>,32> vec{};
};
static_assert(offsetof(State, vec) == 288);
#if defined(FF_WIN64) && !defined(_WIN32)
#define FF_CALL __attribute__((ms_abi))
#else
#define FF_CALL
#endif
using Access = uint64_t (FF_CALL *)(void* state, uint64_t addr, uint64_t value, unsigned op);
using Native = void (FF_CALL *)(void* state, uint64_t moduleBase, Access memory);
struct Block {
    uint32_t pc, offset, count;
};
struct Module {
    std::string name;
    Digest digest{};
    Words text;
    std::vector<Block> blocks;
    Bytes code;
    uint32_t translated = 0;
};
Module compile(std::string name, Words text);
Module loadModule(const Nup&, const std::string&);
struct Executable {
    explicit Executable(const Bytes&);
    ~Executable();
    Executable(const Executable&) = delete;
    Executable& operator=(const Executable&) = delete;
    Native entry(uint32_t offset) const;
    uint8_t* data;
    size_t size;
};
void selfTest();
} // namespace ff

// Standalone x86-64 test. See tests/differential.sh for build and usage.
// Execute each generated block with synthetic state, then single-step the
// corresponding guest instructions through Lichii's unmodified Dynarmic JIT.
#include "aot.hpp"
#include <dynarmic/interface/A64/a64.h>
#include <algorithm>
#include <iostream>
#include <map>
#include <random>
#include <stdexcept>
#include <tuple>

namespace {
using namespace std;
using namespace Dynarmic::A64;
constexpr uint64_t base = 0x1456ab000ULL;

// Compare accesses bytewise so a 128-bit pair can also be two 64-bit transfers.
// Synthetic addresses are never dereferenced as host pointers.
struct Memory {
    map<uint64_t, uint8_t> writes;
    vector<tuple<bool, uint64_t, uint8_t>> trace;

    uint64_t access(bool store, uint64_t addr, uint64_t value, size_t size) {
        if (size != 1 && size != 2 && size != 4 && size != 8) abort();
        uint64_t result = 0;
        for (size_t i = 0; i < size; ++i) {
            auto p = addr + i;
            if (store) writes[p] = uint8_t(value >> (8*i));
            auto prev = writes.find(p);
            uint8_t byte = prev == writes.end() ? uint8_t((p * 0x9e3779b97f4a7c15ULL) >> 56)
                                                : prev->second;
            trace.emplace_back(store, p, byte);
            result |= uint64_t(byte) << (i*8);
        }
        return result;
    }
};

struct NativeState : ff::State {
    Memory mem;
    static uint64_t FF_CALL access(void* state, uint64_t addr, uint64_t value, unsigned op) {
        return static_cast<NativeState*>(state)->mem.access(op & 16, addr, value, op & 15);
    }
};

struct Reference : UserCallbacks {
    const ff::Words& text;
    Memory mem;
    bool exception{};
    explicit Reference(const ff::Words& code) : text(code) {}

    optional<uint32_t> MemoryReadCode(VAddr a) override {
        if (a < base || (a-base)/4 >= text.size() || (a & 3)) return nullopt;
        return text[(a-base)/4];
    }
    uint64_t MemoryRead(VAddr a, size_t n) override { return mem.access(false, a, 0, n); }
    void MemoryWrite(VAddr a, uint64_t value, size_t n) override { mem.access(true, a, value, n); }
    Vector MemoryRead128(VAddr a) override { return {MemoryRead(a,8), MemoryRead(a+8,8)}; }
    void MemoryWrite128(VAddr a, Vector v) override {
        MemoryWrite(a, v[0], 8);
        MemoryWrite(a+8, v[1], 8);
    }
    void ExceptionRaised(VAddr, Exception) override { exception = true; }
    void CallSVC(uint32_t) override { exception = true; }
    void AddTicks(uint64_t) override {}
    uint64_t GetTicksRemaining() override { return 1000; }
    uint64_t GetCNTPCT() override { return 0; }
};

uint32_t packed(uint32_t pstate) {
    return ((pstate >> 16) & 0xc000) | ((pstate >> 21) & 0x100) | ((pstate >> 28) & 1);
}

size_t compare(const ff::Module& m, size_t limit, unsigned trials) {
    Reference callbacks(m.text);
    UserConfig conf{};
    conf.callbacks = &callbacks;
    conf.optimizations = Dynarmic::no_optimizations;
    Jit jit(conf);
    ff::Executable native(m.code);
    size_t checked = 0, words = 0, failed = 0;
    size_t count = limit ? min(m.blocks.size(), limit) : m.blocks.size();
    for (size_t i = 0; i < count; ++i) {
        const auto& b = m.blocks[i * m.blocks.size() / count];
        words += b.count;
        ++checked;
        for (unsigned trial = 0; trial < trials; ++trial) {
            mt19937_64 rng(uint64_t(b.pc) << 32 | trial);
            NativeState s;
            array<uint64_t,31> regs;
            for (auto& val : regs) {
                constexpr uint64_t edges[] = {0,1,0x7fffffff,0x80000000,0xffffffff,
                    0x7fffffffffffffffULL, 0x8000000000000000ULL, UINT64_MAX};
                val = trial & 1 ? edges[rng()%8] : rng();
            }
            copy(regs.begin(), regs.end(), s.x);
            s.x[31] = 0x400000000 + (rng() & 0xffff0);
            s.pc = base + b.pc;
            const uint32_t pstate = uint32_t((trial + b.pc/4) << 28);
            s.nzcv = packed(pstate);
            for (auto& v : s.vec) v = {rng(), rng()};
            jit.SetVectors(s.vec);
            jit.SetPC(s.pc);
            jit.SetRegisters(regs);
            jit.SetSP(s.x[31]);
            jit.SetPstate(pstate);
            callbacks.mem = {};
            callbacks.exception = false;

            native.entry(b.offset)(&s, base, NativeState::access);
            for (unsigned j = 0; j < b.count; ++j) {
                if (jit.GetPC() != base + b.pc + 4*j) {
                    callbacks.exception = true;
                    break;
                }
                if (!Dynarmic::Has(jit.Step(), Dynarmic::HaltReason::Step))
                    throw runtime_error("Dynarmic single-step failed");
                if (callbacks.exception) break;
            }
            auto result = jit.GetRegisters();
            bool mismatch = !equal(result.begin(), result.end(), s.x) ||
                s.x[31] != jit.GetSP() || s.nzcv != packed(jit.GetPstate()) ||
                s.pc != jit.GetPC() || s.vec != jit.GetVectors() || s.mem.trace != callbacks.mem.trace || callbacks.exception;
            if (!mismatch) continue;
            if (++failed <= 12) {
                cerr << m.name << "+0x" << hex << b.pc << " trial " << trial
                     << " unexpected exception=" << callbacks.exception << "\n";
                cerr << "  native/reference pc=" << s.pc << "/" << jit.GetPC()
                     << " nzcv=" << s.nzcv << "/" << packed(jit.GetPstate())
                     << " trace bytes=" << dec << s.mem.trace.size() << "/" << callbacks.mem.trace.size() << "\n";
                for (int k = 0; k < 32; ++k) {
                    auto ref = k == 31 ? jit.GetSP() : result[k];
                    if (s.x[k] != ref)
                        cerr << "  x" << dec << k << "=" << hex << s.x[k] << "/" << ref << "\n";
                }
                cerr << dec;
            }
            break;
        }
    }
    cout << m.name << " checked " << checked << "/" << m.blocks.size() << " blocks ("
         << words << " instructions), " << trials << " states each, " << failed
         << " mismatches" << endl;
    return failed;
}
} // namespace

int main(int argc, char** argv) try {
    if (argc > 3) throw runtime_error("usage: differential [GAME.nup [blocks-per-module, 0=all]]");
    ff::Words cases;
    for (uint32_t c = 0; c < 16; ++c) {
        cases.push_back(0x9a820020 | c << 12);  // CSEL X0, X1, X2, cond
        cases.push_back(0x54000040 | c);       // B.cond +8
    }
    auto synthetic = ff::compile("all conditions", cases);
    if (synthetic.translated != cases.size()) throw runtime_error("missing condition translation");
    auto failed = compare(synthetic, 0, 16);
    // In TBZ/TBNZ the bit number is split across bit 31 and bits 23:19.
    // A displacement of +8 makes fall-through distinguishable from taken.
    ff::Words bits;
    for (uint32_t bit = 0; bit < 64; ++bit) {
        uint32_t index = ((bit & 32) << 26) | ((bit & 31) << 19);
        bits.push_back(0x36000040 | index);
        bits.push_back(0x37000040 | index);
    }
    auto branches = ff::compile("test-bit branches", bits);
    if (branches.translated != bits.size()) throw runtime_error("missing test-bit branch");
    failed += compare(branches, 0, 16);
    if (argc >= 2) {
        ff::Nup game(argv[1]);
        for (auto name : ff::names)
            failed += compare(ff::loadModule(game, name), argc == 3 ? stoull(argv[2]) : 4096, 2);
    }
    return failed ? 1 : 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << std::endl;
    return 2;
}

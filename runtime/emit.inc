    // Precompiled blocks are callable from multiple emulated cores. Keep
    // memory callbacks thread-local to the JIT state passed by the caller.
    static_assert(offsetof(A64JitState, reg) == 0 && offsetof(A64JitState, sp) == 248 &&
                  offsetof(A64JitState, vec) == 288 && offsetof(A64JitState, pc) == 256 && offsetof(A64JitState, cpsr_nzcv) == 264);
    const A64::LocationDescriptor loc{block.Location()};
    if (!conf.enable_cycle_counting && !loc.SingleStepping()) {
        auto match = ff::findBlock(loc.PC());
        // Check guest code again on re-emission after invalidation or mods.
        for (u32 i = 0; i < match.count; ++i) {
            if (conf.callbacks->MemoryReadCode(loc.PC()+4*i) != match.words[i]) {
                match.entry = nullptr;
                break;
            }
        }
        if (match.entry) {
            auto access = +[](void* raw, uint64_t addr, uint64_t value, unsigned op) -> uint64_t {
                auto* state = static_cast<A64JitState*>(raw);
                auto* cb = reinterpret_cast<A64::UserCallbacks*>(state->callbacks);
                if (op & 16) {
                    cb->MemoryWrite(addr, value, op & 15);
                    return 0;
                }
                return cb->MemoryRead(addr, op);
            };
            code.EnableWriting();
            code.align(16);
            const auto* nativeEntry = code.getCurr();
            code.mov(code.ABI_PARAM1, loc.PC());
            code.mov(rax, reinterpret_cast<uintptr_t>(&ff::hit));
            code.call(rax);
            code.mov(code.ABI_PARAM1, code.ABI_JIT_PTR);
            code.mov(code.ABI_PARAM2, match.base);
            code.mov(code.ABI_PARAM3, reinterpret_cast<uintptr_t>(access));
            code.mov(rax, reinterpret_cast<uintptr_t>(match.entry));
            code.call(rax);
            code.ReturnFromRunCode();
            block_ranges.AddRange(boost::icl::discrete_interval<u64>::closed(
                loc.PC(), loc.PC() + 4*match.count - 1), loc);
            auto result = RegisterBlock(loc, nativeEntry, size_t(code.getCurr() - nativeEntry));
            code.DisableWriting();
            return result;
        }
    }

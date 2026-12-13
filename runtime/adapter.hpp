#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
namespace ff {
struct Match {
    const void* entry{};
    uint64_t base{};
    const uint32_t* words{};
    uint32_t count{};
};
void bindModule(const std::string& name, uint64_t base, uint64_t id);
Match findBlock(uint64_t pc);
void hit(uint64_t pc);
}

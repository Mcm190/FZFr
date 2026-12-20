// The memory caps a player gets with nothing set, from their machine. Pure functions (no Vulkan), so
// tests/runtime/gfx/vk/device/test_vk_defaults.py builds them alone and checks them on the GPUs players have reported.
#ifndef VK_DEFAULTS_H
#define VK_DEFAULTS_H

#include <stdint.h>

uint64_t vk_default_sparse_mib(int discrete, int amd, uint64_t vram_mib, uint64_t cap_mib);   // FZFR_SPARSE_MIB unset
uint64_t vk_default_mem_limit_mib(uint64_t ram_mib, uint64_t carveout_mib);   // FZFR_GPU_MEM_LIMIT unset, integrated
uint32_t vk_default_tex_pool_blocks(int discrete, uint64_t vram_mib);  // FZFR_VK_TEX_POOL_MIN unset
uint32_t vk_tex_pool_fit_blocks(uint32_t want, uint64_t budget_mib, uint64_t usage_mib);   // ... that the budget holds
uint64_t vk_default_rt_reserve_mib(uint64_t heap_mib);                 // FZFR_VK_RT_RESERVE unset
uint64_t vk_default_rt_block_mib(int discrete);                        // ... its blocks
// ... the room a discrete GPU's texture pool leaves for it at start: from the targets' lines (0: none) and aspect (0: 16:9)
uint64_t vk_default_rt_early_mib(uint32_t lines, uint32_t aspect_w, uint32_t aspect_h, uint64_t heap_mib);
uint64_t vk_default_ram_low_mib(uint64_t ram_mib);       // FZFR_RAM_LOW unset, integrated
uint64_t vk_default_vma_block_mib(int integrated);       // FZFR_VMA_BLOCK unset
uint32_t vk_default_tex_drop(int discrete, uint64_t vram_mib);   // FZFR_TEX_DROP=auto

#endif

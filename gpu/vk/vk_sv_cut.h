// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "vk_internal.h"

namespace mkwvk {
struct NvnState;
struct Program;
struct DrawArgs;

namespace sv_cut {

constexpr uint32_t kNone = ~0u;

// the draw's offset into the cut's buffer, kNone when it is not cut
uint32_t prepare(const NvnState& s, const Program& p, const DrawArgs& d, VkFormat color0, bool has_depth, uint32_t width, uint32_t height);
Program* variant(const Program& plain);
bool is_variant(const Program& p);
bool bare_variant(const Program& p);
VkDescriptorSetLayout set_layout();
void bind(VkCommandBuffer cmd, const Program& p, uint32_t offset);

}   // namespace sv_cut
}   // namespace mkwvk

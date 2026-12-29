// SPDX-License-Identifier: GPL-3.0-or-later
#include "vk_sv_cut.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "sv_cut_spirv.h"
#include "vk_draw.h"
#include "vk_jobs.h"
#include "vk_rt.h"
#include "vk_shader.h"
#include "vk_texture.h"
#include "vk_work.h"   // last: it wraps the Vulkan calls of the headers before it

namespace mkwvk::sv_cut {
namespace {

constexpr uint32_t kCameras = 4, kFrames = 8, kDrawsPerFrame = 1024, kSlots = kFrames * kDrawsPerFrame;
constexpr uint32_t kMarks = 1u << 16;   // a stamp and a tag each
static_assert(sv_cut_spirv::kStackShift == 2 * kMarks && sv_cut_spirv::kMaskBase == 4 * kMarks);
constexpr uint64_t kMarksBytes = ((uint64_t)sv_cut_spirv::kMaskBase + sv_cut_spirv::kMaskSide * sv_cut_spirv::kMaskSide) * 4;
constexpr uint32_t kHold = 12, kFade = 6;   // frames a mark keeps its draw cut, then fades it out
constexpr uint32_t kSide = 256, kPlaceSlots = 4, kPlaceFloats = 1 + kPlaceSlots * kSide * kSide;   // float 0 holds -1e30 for no map
constexpr float kNoFloor = -1e30f;
constexpr float kPathBuffer = 1.0f;   // metres: a sample counts as walk only if every sample this near it is walk

// RX_VK_SV_CUT_KEEP=<file>: programs listed in it (hex keys, as the census logs them) get no cut, read again when it changes
bool kept(uint64_t key) {
    static const char* path = std::getenv("RX_VK_SV_CUT_KEEP");
    if (!path || !*path) return false;
    static std::mutex mu;
    static std::vector<uint64_t> keys;
    static int64_t next = 0, size = -1, time = -1;
    std::lock_guard lk(mu);
    const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (now >= next) {
        next = now + 300;
        std::error_code ec;
        const int64_t sz = (int64_t)std::filesystem::file_size(path, ec);
        const int64_t tm = ec ? 0 : (int64_t)std::filesystem::last_write_time(path, ec).time_since_epoch().count();
        if (!ec && (sz != size || tm != time)) {
            size = sz, time = tm;
            keys.clear();
            if (FILE* f = std::fopen(path, "rb")) {
                std::string text;
                char buf[4096];
                for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
                std::fclose(f);
                for (const char* q = text.c_str(); *q;) {
                    char* e;
                    const uint64_t k = std::strtoull(q, &e, 16);
                    if (e == q) { q++; continue; }
                    keys.push_back(k);
                    q = e;
                }
            }
            std::sort(keys.begin(), keys.end());
            logf("vk: sv cut: RX_VK_SV_CUT_KEEP: %zu programs get no cut", keys.size());
        }
    }
    return std::binary_search(keys.begin(), keys.end(), key);
}
constexpr uint64_t kVariantBits = 0x5356000000004355ull;

struct Cut {
    bool on = false;
    float link[3]{}, floor = 0, edge = 0, radius = 0;
    uint32_t loose = 0, bones_bytes = 0;
    uint32_t foe_n = 0;
    float foe[sv_cut_spirv::kFoes][4]{};
    const float* h = nullptr;
    const uint8_t* walk = nullptr;
    uint32_t n = 0, gen = 0;
    float x0 = 0, z0 = 0, step = 1;
};

struct CutProgram {
    Program p;
    bool bare = false;
};

enum class Made : uint8_t { None, Building, Ready, Impossible };
struct Entry {
    const Program* plain = nullptr;
    Made made = Made::None;
    std::unique_ptr<CutProgram> program;
};

std::mutex mu;
std::unordered_map<uint64_t, Entry> entries;
std::vector<std::unique_ptr<CutProgram>> let_be;

constexpr size_t kTable = 1u << 14;
std::atomic<const CutProgram*>* table = nullptr;
std::atomic<bool> any_made{false};
size_t table_slot(const void* p) { return (size_t)(((uint64_t)(uintptr_t)p * 0x9e3779b97f4a7c15ull) >> 50) & (kTable - 1); }
bool table_put(const CutProgram* v) {
    if (!table) {
        table = new std::atomic<const CutProgram*>[kTable];
        for (size_t i = 0; i < kTable; i++) table[i].store(nullptr, std::memory_order_relaxed);
    }
    for (size_t k = 0, i = table_slot(&v->p); k < kTable / 2; k++, i = (i + 1) & (kTable - 1))
        if (!table[i].load(std::memory_order_relaxed)) {
            table[i].store(v, std::memory_order_release);
            any_made.store(true, std::memory_order_release);
            return true;
        }
    return false;
}
const CutProgram* find(const Program& p) {
    if (!any_made.load(std::memory_order_acquire)) return nullptr;
    for (size_t k = 0, i = table_slot(&p); k < kTable / 2; k++, i = (i + 1) & (kTable - 1)) {
        const CutProgram* v = table[i].load(std::memory_order_acquire);
        if (!v) return nullptr;
        if (&v->p == &p) return v;
    }
    return nullptr;
}

uint64_t entry_key(const Program& p) { return (p.key * 0x9e3779b97f4a7c15ull) ^ (p.variant + 0x2545f4914f6cdd1dull); }

void copy_shape(const Program& from, Program& to) {
    to.key = from.key, to.variant = from.variant;
    to.failed = from.failed, to.compute = from.compute;
    to.stages = from.stages;
    to.workgroup = from.workgroup, to.shared_memory = from.shared_memory;
    to.mesh = from.mesh;
    to.fallback = from.fallback, to.fallback_task = from.fallback_task, to.fallback_topology = from.fallback_topology;
    to.fallback_vertices_per_workgroup = from.fallback_vertices_per_workgroup;
    to.fallback_record_words = from.fallback_record_words, to.fallback_payload_words = from.fallback_payload_words;
    to.fallback_task_threads = from.fallback_task_threads;
    to.answers = from.answers, to.questions = from.questions;
    std::copy(std::begin(from.codes), std::end(from.codes), std::begin(to.codes));
}

std::unique_ptr<Program> snapshot(const Program& plain) {
    auto c = std::make_unique<Program>();
    copy_shape(plain, *c);
    for (Stage& st : c->stages) st.module = VK_NULL_HANDLE;
    return c;
}

std::atomic<int> refused_told{0};

std::unique_ptr<CutProgram> make(const Program& plain) {
    if (plain.failed || plain.compute || plain.stages.empty()) return nullptr;
    size_t fragment = plain.stages.size();
    for (size_t k = 0; k < plain.stages.size(); k++) {
        if (plain.stages[k].renodx) return nullptr;
        if (plain.stages[k].vk_stage == VK_SHADER_STAGE_FRAGMENT_BIT) fragment = k;
    }
    const bool bare = fragment == plain.stages.size();
    std::vector<uint32_t> code;
    if (bare) code = sv_cut_spirv::bare_fragment();
    else if (!program_cache_stage_code(plain, fragment, code)) return nullptr;
    std::vector<uint32_t> cut;
    const char* why = "";
    if (!sv_cut_spirv::patch(code, cut, &why)) {
        if (refused_told++ < 6) logf("vk: sv cut: program %016llx takes no cut: %s", (unsigned long long)plain.key, why);
        return nullptr;
    }

    auto cv = std::make_unique<CutProgram>();
    cv->bare = bare;
    Program* v = &cv->p;
    copy_shape(plain, *v);
    v->failed = false;
    if (bare) {
        Stage st;
        st.nvn_stage = 1;
        st.vk_stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        v->stages.push_back(std::move(st));
        fragment = v->stages.size() - 1;
    }
    v->variant = plain.variant ^ kVariantBits;
    bool ok = true;
    for (size_t k = 0; k < v->stages.size() && ok; k++) {
        Stage& st = v->stages[k];
        st.module = VK_NULL_HANDLE;
        if (k != fragment && st.code) continue;
        std::vector<uint32_t> own;
        const std::vector<uint32_t>* words = &cut;
        if (k != fragment) {
            ok = program_cache_stage_code(plain, k, own);
            words = &own;
        }
        st.code.reset();
        st.module = ok ? make_program_module(*words, plain.key) : VK_NULL_HANDLE;
        ok = ok && st.module != VK_NULL_HANDLE;
    }
    if (!ok) {
        for (Stage& st : v->stages)
            if (!st.code && st.module) stage_module_destroy(st.module), st.module = VK_NULL_HANDLE;
        return nullptr;
    }
    v->ready.store(true, std::memory_order_release);
    return cv;
}

struct Recent {
    const Program* plain = nullptr;
    uint64_t key = 0, variant = 0;
    Program* v = nullptr;
};
thread_local Recent recent[64];

struct Gpu {
    std::mutex mu;
    std::atomic<int> state{0};   // 0 not tried, 1 ready, 2 failed
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation memory = nullptr;
    uint8_t* mapped = nullptr;
    uint32_t stride = 256;
    VkBuffer marks = VK_NULL_HANDLE;
    VmaAllocation marks_memory = nullptr;
    const volatile uint32_t* marks_seen = nullptr;
    VkBuffer places = VK_NULL_HANDLE;
    VmaAllocation places_memory = nullptr;
    float* places_mapped = nullptr;
};
Gpu gpu;

bool make_gpu() {
    if (!dev.vk13.shaderDemoteToHelperInvocation) return logf("vk: sv cut: the device has no demote to helper invocation: off"), false;
    if (!dev.features.fragmentStoresAndAtomics) return logf("vk: sv cut: the device has no fragment stores: off"), false;
    const VkDescriptorSetLayoutBinding b[3] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                               {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                               {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 3, li.pBindings = b;
    if (vkCreateDescriptorSetLayout(dev.device, &li, nullptr, &gpu.layout) != VK_SUCCESS) return false;
    const VkDescriptorPoolSize size[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2}};
    VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pc.maxSets = 1, pc.poolSizeCount = 2, pc.pPoolSizes = size;
    if (vkCreateDescriptorPool(dev.device, &pc, nullptr, &gpu.pool) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = gpu.pool, ai.descriptorSetCount = 1, ai.pSetLayouts = &gpu.layout;
    if (vkAllocateDescriptorSets(dev.device, &ai, &gpu.set) != VK_SUCCESS) return false;
    const uint64_t align = std::max<uint64_t>(dev.props.limits.minUniformBufferOffsetAlignment, 16);
    gpu.stride = (uint32_t)((std::max<uint64_t>(sv_cut_spirv::kBytes, 256) + align - 1) / align * align);
    void* at = nullptr;
    if (!create_buffer((uint64_t)kSlots * gpu.stride, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true, gpu.buffer, gpu.memory, &at) || !at)
        return false;
    gpu.mapped = (uint8_t*)at;
    const uint64_t marks_bytes = kMarksBytes;
    void* marks_at = nullptr;
    if (!create_buffer_cached(marks_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, gpu.marks, gpu.marks_memory, &marks_at) || !marks_at) return false;
    std::memset(marks_at, 0, marks_bytes);
    flush_mapped_range(gpu.marks_memory, 0, marks_bytes);
    gpu.marks_seen = (const volatile uint32_t*)marks_at;
    const uint64_t places_bytes = (uint64_t)kPlaceFloats * 4;
    void* places_at = nullptr;
    if (!create_buffer(places_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true, gpu.places, gpu.places_memory, &places_at) || !places_at)
        return false;
    gpu.places_mapped = (float*)places_at;
    std::fill(gpu.places_mapped, gpu.places_mapped + kPlaceFloats, kNoFloor);
    flush_mapped_range(gpu.places_memory, 0, places_bytes);
    const VkDescriptorBufferInfo bi[3] = {{gpu.buffer, 0, sv_cut_spirv::kBytes}, {gpu.marks, 0, marks_bytes}, {gpu.places, 0, places_bytes}};
    VkWriteDescriptorSet w[3]{};
    for (int i = 0; i < 3; i++) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = gpu.set, w[i].dstBinding = (uint32_t)i, w[i].descriptorCount = 1, w[i].pBufferInfo = &bi[i];
        w[i].descriptorType = i ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    }
    vkUpdateDescriptorSets(dev.device, 3, w, 0, nullptr);
    logf("vk: sv cut: ready (%u blocks of %u bytes, %u marks, %u maps of %ux%u)", kSlots, gpu.stride, kMarks, kPlaceSlots, kSide, kSide);
    return true;
}
bool gpu_ready() {
    const int s = gpu.state.load(std::memory_order_acquire);
    if (s) return s == 1;
    std::lock_guard lk(gpu.mu);
    if (!gpu.state.load(std::memory_order_relaxed)) gpu.state.store(make_gpu() ? 1 : 2, std::memory_order_release);
    return gpu.state.load(std::memory_order_relaxed) == 1;
}

std::atomic<uint64_t> n_cut{0}, n_waiting{0}, n_made{0}, n_given{0}, n_marked{0};

enum Why : int { kNoDepth, kNoTest, kNoWrite, kBlended, kColour, kSmall, kRenodx, kBones, kNoCamera, kNoBlock, kFull, kWhys };
constexpr const char* kWhyNames[kWhys] = {"no depth target", "no depth test", "no depth write",  "blended",        "not the scene's colour",
                                          "small target",    "RenoDX",        "bones",           "no camera block", "camera refused",
                                          "too many draws"};
std::atomic<uint64_t> n_why[kWhys]{};
constexpr uint32_t kC3Top[] = {47, 48, 96, 192, 512, 2048, ~0u};   // bytes, the top of each bucket
std::atomic<uint64_t> n_c3[std::size(kC3Top)]{};
std::mutex census_mu;
std::unordered_map<uint64_t, uint64_t> census_given;   // program key -> draws given a block, while see_through_loose has 256
std::atomic<uint64_t> scene_size{0};   // width << 32 | height of the last scene colour target

// RX_VK_SV_CUT_LOOSE and ini see_through_loose bits, for tests: 1 bones, 2 blended, 4 no depth write, 8 any colour target, 32 no depth test, 64 small target, 256 logs the programs given a block, 512 cuts every draw
uint32_t loose() {
    static const uint32_t v = [] {
        const char* e = std::getenv("RX_VK_SV_CUT_LOOSE");
        const uint32_t bits = e ? (uint32_t)std::strtoul(e, nullptr, 0) : 0u;
        if (bits) logf("vk: sv cut: RX_VK_SV_CUT_LOOSE=%u: rules left out for a test", bits);
        return bits;
    }();
    return v;
}

bool writes_colour0(const Program& p, const NvnState& s) {
    for (const Stage& st : p.stages)
        if (st.vk_stage == VK_SHADER_STAGE_FRAGMENT_BIT) return st.info.stores_frag_color[0] && (s.chmask.mask & 0xFu);
    return false;
}

std::mutex host_mu;
uint64_t host_frame = ~0ull, host_told_frame = 0;
Cut host_cut;

const Cut& frame_cut() {
    thread_local uint64_t seen = ~0ull;
    thread_local Cut mine;
    const uint64_t now = texture_frame_no();
    if (seen == now) return mine;
    seen = now;
    std::lock_guard lk(host_mu);
    if (host_frame != now) {
        host_frame = now;
        if (gpu.state.load(std::memory_order_acquire) == 1) invalidate_mapped(gpu.marks_memory, kMarksBytes);
        const bool was_on = host_cut.on;
        host_cut = Cut{};
        static MkwVkSurvivors f;
        if (host && host->survivors_hud) {
            host->survivors_hud(&f);
            if (f.cut_on) {
                host_cut.on = true;
                for (int i = 0; i < 3; i++) host_cut.link[i] = f.cut_link[i];
                host_cut.floor = f.cut_floor, host_cut.edge = f.cut_edge, host_cut.radius = f.cut_radius;
                if (f.cut_h && f.cut_walk && f.cut_n >= 2 && f.cut_n <= (int32_t)kSide) {
                    host_cut.h = f.cut_h, host_cut.walk = f.cut_walk, host_cut.n = (uint32_t)f.cut_n, host_cut.gen = f.cut_gen;
                    host_cut.x0 = f.cut_x0, host_cut.z0 = f.cut_z0, host_cut.step = f.cut_step;
                }
                host_cut.loose = (uint32_t)f.cut_loose, host_cut.bones_bytes = (uint32_t)f.cut_bones_bytes;
                host_cut.foe_n = (uint32_t)std::clamp(f.cut_foe_n, 0, (int32_t)sv_cut_spirv::kFoes);
                std::memcpy(host_cut.foe, f.cut_foe, sizeof host_cut.foe);
                static uint32_t told_loose = ~0u, told_bones = ~0u;
                if (host_cut.loose != told_loose || host_cut.bones_bytes != told_bones)
                    logf("vk: sv cut: see_through_loose %u, see_through_bones_bytes %u", told_loose = host_cut.loose,
                         told_bones = host_cut.bones_bytes);
            }
        }
        if (host_cut.on != was_on) logf("vk: sv cut: %s at frame %llu", host_cut.on ? "on" : "off", (unsigned long long)now);
        if (host_cut.on && now - host_told_frame >= 600) {
            host_told_frame = now;
            logf("vk: sv cut: frame %llu: %llu draws cut, %llu copies made, %llu draws waited for a copy", (unsigned long long)now,
                 (unsigned long long)n_cut.load(), (unsigned long long)n_made.load(), (unsigned long long)n_waiting.load());
            char why[640];
            size_t at = 0;
            for (int i = 0; i < kWhys && at < sizeof why; i++)
                at += (size_t)std::snprintf(why + at, sizeof why - at, "%s%s %llu", i ? ", " : "", kWhyNames[i],
                                            (unsigned long long)n_why[i].load(std::memory_order_relaxed));
            logf("vk: sv cut: %llu draws given a block, %llu of them cut (in the circle); none for: %s", (unsigned long long)n_given.load(),
                 (unsigned long long)n_marked.load(), why);
            std::lock_guard ck(census_mu);
            if (!census_given.empty()) {
                std::vector<std::pair<uint64_t, uint64_t>> v(census_given.begin(), census_given.end());
                std::sort(v.begin(), v.end());
                logf("vk: sv cut: %zu programs given a block over the last 600 frames:", v.size());
                for (size_t i = 0; i < v.size(); i += 8) {
                    char line[400];
                    size_t n = 0;
                    for (size_t j = i; j < v.size() && j < i + 8 && n < sizeof line; j++)
                        n += (size_t)std::snprintf(line + n, sizeof line - n, " %016llx:%llu", (unsigned long long)v[j].first,
                                                   (unsigned long long)v[j].second);
                    logf("vk: sv cut: given:%s", line);
                }
                census_given.clear();
            }
            logf("vk: sv cut: draws with 7+ vertex inputs by vertex c3 bytes: under 48 %llu, 48 %llu, 49-96 %llu, 97-192 %llu, "
                 "193-512 %llu, 513-2048 %llu, over 2048 %llu",
                 (unsigned long long)n_c3[0].load(), (unsigned long long)n_c3[1].load(), (unsigned long long)n_c3[2].load(),
                 (unsigned long long)n_c3[3].load(), (unsigned long long)n_c3[4].load(), (unsigned long long)n_c3[5].load(),
                 (unsigned long long)n_c3[6].load());
        }
    }
    mine = host_cut;
    return mine;
}

struct Key {
    uint64_t addr;
    float vp[6];   // x, y, width, height, depth near, depth far
    uint32_t w, h;
};
static_assert(sizeof(Key) == 40, "Key is compared with memcmp");

constexpr size_t kFloats = sv_cut_spirv::kVec4s * 4;
std::mutex block_mu;
uint64_t block_frame = ~0ull;
Key block_key[kCameras];
float block_b[kCameras][kFloats];
bool block_ok[kCameras];
uint32_t block_n = 0;
std::atomic<int> block_told{0};

std::mutex places_mu;
uint32_t places_gen = ~0u, places_slot = 0;
const float* places_h = nullptr;
std::atomic<uint64_t> upload_us{0}, upload_n{0};

// the first float of the map's slot in binding 2, its samples the floor where Link can stand, kNoFloor elsewhere and on its border
uint32_t places_first(const Cut& c) {
    if (!c.n) return 0;
    std::lock_guard lk(places_mu);
    if (c.gen != places_gen || c.h != places_h) {
        const auto t0 = std::chrono::steady_clock::now();
        places_slot = (places_slot + 1) % kPlaceSlots;
        float* out = gpu.places_mapped + 1 + (size_t)places_slot * kSide * kSide;
        const int n = (int)c.n, r = c.step > 0 ? (int)std::lround(kPathBuffer / c.step) : 0;
        std::vector<uint8_t> ok((size_t)n * n), rows((size_t)n * n);
        for (int i = 0; i < n; i++)
            for (int j = 0; j < n; j++) {
                const size_t s = (size_t)i * n + j;
                ok[s] = i > 0 && j > 0 && i + 1 < n && j + 1 < n && c.walk[s] == 1 && std::isfinite(c.h[s]);
            }
        for (int i = 0; i < n; i++)
            for (int j = 0; j < n; j++) {
                uint8_t all = 1;
                for (int d = -r; d <= r && all; d++) all = j + d >= 0 && j + d < n && ok[(size_t)i * n + j + d];
                rows[(size_t)i * n + j] = all;
            }
        for (int i = 0; i < n; i++)
            for (int j = 0; j < n; j++) {
                uint8_t all = 1;
                for (int d = -r; d <= r && all; d++) all = i + d >= 0 && i + d < n && rows[(size_t)(i + d) * n + j];
                const size_t s = (size_t)i * n + j;
                out[s] = all ? c.h[s] : kNoFloor;
            }
        flush_mapped_range(gpu.places_memory, (1 + (uint64_t)places_slot * kSide * kSide) * 4, (uint64_t)c.n * c.n * 4);
        places_gen = c.gen, places_h = c.h;
        upload_us.fetch_add((uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count(),
                            std::memory_order_relaxed);
        upload_n.fetch_add(1, std::memory_order_relaxed);
    }
    return 1 + places_slot * kSide * kSide;
}

bool camera_block(const Key& k, const Cut& c, float* out) {
    thread_local uint64_t last_frame = ~0ull;
    thread_local Key last_key;
    thread_local float last_b[kFloats];
    thread_local bool last_ok = false;
    const uint64_t now = texture_frame_no();
    if (last_frame == now && !std::memcmp(&last_key, &k, sizeof k)) {
        if (last_ok) std::memcpy(out, last_b, sizeof last_b);
        return last_ok;
    }
    bool ok = false;
    float b[kFloats];
    {
        std::lock_guard lk(block_mu);
        if (block_frame != now) block_frame = now, block_n = 0;
        uint32_t i = 0;
        while (i < block_n && std::memcmp(&block_key[i], &k, sizeof k)) i++;
        if (i < block_n) {
            ok = block_ok[i];
            if (ok) std::memcpy(last_b, block_b[i], sizeof last_b);
        } else if (block_n < kCameras) {
            float cam[0x130 / 4];
            ok = ub_read(k.addr, cam, sizeof cam) && sv_cut_spirv::fill_block(cam, k.vp, k.w, k.h, c.link, c.floor, c.radius, c.edge, b);
            if (ok && c.n) sv_cut_spirv::set_places(b, c.x0, c.z0, c.step, c.n, places_first(c));
            if (ok) sv_cut_spirv::set_foes(b, c.foe, c.foe_n);
            block_key[block_n] = k, block_ok[block_n] = ok;
            if (ok) std::memcpy(block_b[block_n], b, sizeof b), std::memcpy(last_b, b, sizeof b);
            block_n++;
            if (ok) {
                static uint64_t told_at = 0;
                if (block_told++ < 3 || now - told_at >= 300 || told_at == now) {
                    told_at = now;
                    const float* m = cam + 0x30 / 4;
                    const float at[2][3] = {{c.link[0], c.link[1] + sv_cut_spirv::kFocusUp, c.link[2]}, {c.link[0], c.link[1], c.link[2]}};
                    float px[2][3];
                    for (int q = 0; q < 2; q++) {
                        float cl[4];
                        for (int r = 0; r < 4; r++) cl[r] = m[r * 4] * at[q][0] + m[r * 4 + 1] * at[q][1] + m[r * 4 + 2] * at[q][2] + m[r * 4 + 3];
                        const float w = cl[3] != 0 ? cl[3] : 1;
                        px[q][0] = (k.vp[0] + k.vp[2] * (cl[0] / w + 1) / 2) / k.w;
                        px[q][1] = (k.vp[1] + k.vp[3] * (1 - cl[1] / w) / 2) / k.h;
                        px[q][2] = cl[2] / w;
                    }
                    const uint64_t un = upload_n.load(std::memory_order_relaxed);
                    logf("vk: sv cut: frame %llu camera %llx: eye %.2f %.2f %.2f, Link %.2f %.2f %.2f, %.2f m apart, axis %.3f %.3f %.3f, "
                         "target %ux%u, viewport %.0f %.0f %.0f %.0f; on screen (0-1): middle %.3f %.3f (z %.4f), feet %.3f %.3f; "
                         "places %ux%u every %.2f m (map %llu, %llu uploads of %.2f ms), circle %.2f m; view-projection %.7g %.7g %.7g %.7g %.7g %.7g %.7g "
                         "%.7g %.7g %.7g %.7g %.7g %.7g %.7g %.7g %.7g",
                         (unsigned long long)now, (unsigned long long)k.addr, b[16], b[17], b[18], c.link[0], c.link[1], c.link[2], b[19],
                         b[20], b[21], b[22], k.w, k.h, k.vp[0], k.vp[1], k.vp[2], k.vp[3], px[0][0], px[0][1], px[0][2], px[1][0], px[1][1],
                         c.n, c.n, c.step, (unsigned long long)c.gen, (unsigned long long)un,
                         un ? upload_us.load(std::memory_order_relaxed) / 1000.0 / un : 0.0, c.radius, m[0], m[1],
                         m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15]);
                }
            }
        }
    }
    last_frame = now, last_key = k, last_ok = ok;
    if (ok) std::memcpy(out, last_b, sizeof last_b);
    return ok;
}

uint64_t draw_key(const NvnState& s, const Program& p, const DrawArgs& d) {
    uint64_t h = p.key;
    const auto mix = [&h](uint64_t v) {
        h = (h ^ v) * 0x9e3779b97f4a7c15ull;
        h ^= h >> 29;
    };
    mix(d.ibuf), mix(d.indirect), mix((uint64_t)(uint32_t)d.first << 32 | (uint32_t)d.count);
    mix((uint64_t)(uint32_t)d.base_vertex << 32 | (uint32_t)d.instances), mix(s.vbuf[0].address), mix(s.vbuf[1].address);
    return h;
}

std::mutex draw_mu;
uint64_t draw_frame[kFrames];
uint32_t draw_n[kFrames];

uint32_t draw_block(const float* camera, uint64_t key, uint64_t now, bool every, bool& marked) {
    const uint64_t h = key * 0xd6e8feb86659fd93ull;
    const uint32_t slot = (uint32_t)(h >> 48) & (kMarks - 1), tag = (uint32_t)h | 1u, stamp = (uint32_t)now + 1;
    const auto held = [&](uint32_t at) {
        const uint32_t seen = gpu.marks_seen[at], seen_tag = gpu.marks_seen[at + 1], age = stamp - seen;
        if (!seen || seen_tag != tag || age > kHold + kFade) return 0.0f;
        return age <= kHold ? 1.0f : (float)(kHold + kFade - age) / kFade;
    };
    float on = every ? 1.0f : held(2 * slot);
    if (on <= 0) on = -held(sv_cut_spirv::kStackShift + 2 * slot);
    uint32_t off;
    {
        std::lock_guard lk(draw_mu);
        const uint32_t ring = (uint32_t)(now % kFrames);
        if (draw_frame[ring] != now + 1) draw_frame[ring] = now + 1, draw_n[ring] = 0;
        if (draw_n[ring] >= kDrawsPerFrame) return kNone;
        off = (ring * kDrawsPerFrame + draw_n[ring]++) * gpu.stride;
    }
    float b[kFloats];
    std::memcpy(b, camera, sizeof b);
    b[26] = on;
    const uint32_t words[sv_cut_spirv::kWords] = {2 * slot, 2 * slot + 1, stamp, tag};
    std::memcpy(gpu.mapped + off, b, sizeof b);
    std::memcpy(gpu.mapped + off + sizeof b, words, sizeof words);
    flush_mapped_range(gpu.memory, off, sv_cut_spirv::kBytes);
    marked = on != 0;
    return off;
}

}   // namespace

uint32_t prepare(const NvnState& s, const Program& p, const DrawArgs& d, VkFormat color0, bool has_depth, uint32_t width, uint32_t height) {
    if (p.compute) return kNone;
    const Cut& c = frame_cut();
    if (!c.on) return kNone;
    const auto no = [](Why w) {
        n_why[w].fetch_add(1, std::memory_order_relaxed);
        return kNone;
    };
    const uint32_t lax = loose() | c.loose;
    if (!has_depth) return no(kNoDepth);
    if (!s.ds.dt && !(lax & 32)) return no(kNoTest);
    if (!s.ds.dw && !(lax & 4)) return no(kNoWrite);
    if ((s.color.blend_en & 1) && writes_colour0(p, s) && !(lax & 2)) return no(kBlended);
    const bool scene = rt::scene_color(color0);
    if (!scene && color0 != VK_FORMAT_UNDEFINED && !(lax & 8)) return no(kColour);
    if ((width < 64 || (uint64_t)width * height < rt::kSceneMinArea) && !(lax & 64)) return no(kSmall);
    const uint64_t size = (uint64_t)width << 32 | height;
    if (scene) scene_size.store(size, std::memory_order_relaxed);
    else if (scene_size.load(std::memory_order_relaxed) != size && !(lax & 8)) return no(kColour);
    if (!gpu_ready()) return kNone;
    for (const Stage& st : p.stages)
        if (st.renodx) return no(kRenodx);
    if (s.nvattr >= 7 && s.ubo[0][3].addr) {
        const uint32_t c3 = (uint32_t)s.ubo[0][3].size;
        size_t b = 0;
        while (c3 > kC3Top[b]) b++;
        n_c3[b].fetch_add(1, std::memory_order_relaxed);
        if (c.bones_bytes && c3 >= c.bones_bytes && !(lax & 1)) return no(kBones);
    }
    int geometry = 0;
    for (const Stage& st : p.stages)
        if (st.nvn_stage == 7) geometry = 7;
    const nvn_p_bind_buf& cam = s.ubo[geometry][0];
    if (!cam.addr || cam.size < 0x230) return no(kNoCamera);
    Key k;
    std::memset(&k, 0, sizeof k);
    k.addr = cam.addr, k.w = width, k.h = height;
    float vx = s.viewport[0][0], vy = s.viewport[0][1], vw = s.viewport[0][2], vh = s.viewport[0][3];
    if (vw == 0.0f && vh == 0.0f) vx = 0, vy = 0, vw = (float)width, vh = (float)height;
    k.vp[0] = vx, k.vp[1] = vy, k.vp[2] = vw, k.vp[3] = vh;
    k.vp[4] = std::clamp(s.depth_near, 0.0f, 1.0f), k.vp[5] = std::clamp(s.depth_far, 0.0f, 1.0f);
    float camera[kFloats];
    if (!camera_block(k, c, camera)) return no(kNoBlock);
    if (kept(p.key)) return kNone;
    bool marked = false;
    const uint32_t off = draw_block(camera, draw_key(s, p, d), texture_frame_no(), (lax & 512) != 0, marked);
    if (off == kNone) return no(kFull);
    if (marked) n_marked.fetch_add(1, std::memory_order_relaxed);
    if (lax & 256) {
        std::lock_guard lk(census_mu);
        census_given[p.key]++;
    }
    n_given.fetch_add(1, std::memory_order_relaxed);
    return off;
}

Program* variant(const Program& plain) {
    if (plain.compute || plain.failed || !plain.ready.load(std::memory_order_acquire) || !gpu_ready()) return nullptr;
    Recent& r = recent[((uintptr_t)&plain >> 4) & 63];
    if (r.plain == &plain && r.key == plain.key && r.variant == plain.variant) return r.v;
    std::lock_guard lk(mu);
    const uint64_t key = entry_key(plain);
    Entry& e = entries[key];
    if (e.plain != &plain) {
        if (e.program) let_be.push_back(std::move(e.program));
        e = Entry{};
        e.plain = &plain;
    }
    switch (e.made) {
    case Made::Ready: r = {&plain, plain.key, plain.variant, &e.program->p}; return &e.program->p;
    case Made::Impossible: r = {&plain, plain.key, plain.variant, nullptr}; return nullptr;
    case Made::Building: n_waiting++; return nullptr;
    case Made::None: break;
    }
    e.made = Made::Building;
    n_waiting++;
    const Program* from = &plain;
    std::shared_ptr<Program> snap = snapshot(plain);
    jobs_push_late([from, snap, key] {
        std::unique_ptr<CutProgram> v = make(*snap);
        std::lock_guard lk(mu);
        if (v && !table_put(v.get())) {
            let_be.push_back(std::move(v));
            static std::atomic<int> told{0};
            if (!told++) logf("vk: sv cut: the copies' table is full: no more are made this session");
        }
        const auto it = entries.find(key);
        if (it == entries.end() || it->second.plain != from) {
            if (v) let_be.push_back(std::move(v));
            return;
        }
        it->second.made = v ? Made::Ready : Made::Impossible;
        if (v) n_made++;
        it->second.program = std::move(v);
    }, nullptr, [from, key] {
        std::lock_guard lk(mu);
        const auto it = entries.find(key);
        if (it != entries.end() && it->second.plain == from && it->second.made == Made::Building) it->second.made = Made::Impossible;
    });
    return nullptr;
}

bool is_variant(const Program& p) { return find(p) != nullptr; }

bool bare_variant(const Program& p) {
    const CutProgram* v = find(p);
    return v && v->bare;
}

VkDescriptorSetLayout set_layout() { return gpu_ready() ? gpu.layout : VK_NULL_HANDLE; }

void bind(VkCommandBuffer cmd, const Program& p, uint32_t offset) {
    n_cut++;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p.layout, sv_cut_spirv::kSet, 1, &gpu.set, 1, &offset);
}

}   // namespace mkwvk::sv_cut

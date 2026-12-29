// Authored API spies around functions inserted from vk_framegen.cpp by test_upscale_independent.py.
#ifdef _WIN32
#define _CRT_SECURE_NO_WARNINGS
#endif
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <utility>
#include <vector>
#include "colour_vision.h"
#include "n64_rules.h"
#include "sharpen_rules.h"
#include "vk_present_rect.h"
using namespace mkwvk;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); std::exit(1); } } while (0)
using VkImage = uint64_t;
using VkImageView = uint64_t;
using VkSampler = uint64_t;
using VkCommandBuffer = int;
using VkDescriptorType = int;
using VkImageUsageFlags = int;
using VkFormat = int;
constexpr uint64_t VK_NULL_HANDLE = 0;
constexpr int VK_SUCCESS = 0, VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO = 1;
constexpr int VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER = 2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE = 3;
constexpr int VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE = 4, VK_FILTER_LINEAR = 5, VK_FILTER_NEAREST = 6;
constexpr int VK_FORMAT_R16G16B16A16_SFLOAT = 10, VK_FORMAT_R8G8B8A8_UNORM = 7, VK_IMAGE_LAYOUT_GENERAL = 8, VK_IMAGE_ASPECT_COLOR_BIT = 9;
constexpr int VK_IMAGE_USAGE_SAMPLED_BIT = 1, VK_IMAGE_USAGE_TRANSFER_DST_BIT = 2;
constexpr int VK_IMAGE_USAGE_STORAGE_BIT = 4, VK_IMAGE_USAGE_TRANSFER_SRC_BIT = 8;
// A SPIR-V header whose version word tells the shaders apart, and one rgba8 storage image type.
#define SPV(tag) {0x07230203u, tag, 0, 9, 0, (9u << 16) | 25u, 1, 2, 1, 0, 0, 0, 2, 4}
constexpr uint32_t kFilter = 3, kEasu = 31, kRcas = 32, kColour = 33, kPq = 100;
const uint32_t FG_SCALE_COMP_SPV[] = SPV(kFilter), FSR1_EASU_COMP_SPV[] = SPV(kEasu), FSR1_RCAS_COMP_SPV[] = SPV(kRcas),
               COLOUR_VISION_COMP_SPV[] = SPV(kColour);
struct Img { VkImage image = 0; VkImageView view = 0; };
struct Pipe { uint64_t set = 0, layout = 0, pipe = 0; };
struct VkSamplerCreateInfo {
    int sType, addressModeU = 0, addressModeV = 0, addressModeW = 0;
    float maxLod = 0; int magFilter = 0, minFilter = 0;
};
struct Offset { int x = 0, y = 0, z = 0; };
struct Layers { int aspect = 0, level = 0, first = 0, count = 0; };
struct VkImageBlit { Layers srcSubresource, dstSubresource; Offset srcOffsets[2], dstOffsets[2]; };
struct { int upscale = 0, sharpness = 0, framegen = 0, colour_vision = 0; } opts;
struct SpyMutex {
    bool held = false;
    void lock() { CHECK(!held); held = true; }
    void unlock() { CHECK(held); held = false; }
};
struct { bool push_descriptor = true, offscreen = false; int device = 1; SpyMutex present_mu; } dev;
// Only used by framegen_on and by the original scaler's negative control. No interpolation is initialized.
struct {
    bool init = false, failed = false, thread_started = false;
    Pipe scale; VkSampler linear = 0; Img cropped, scaled;
    uint32_t cropped_w = 0, cropped_h = 0, scaled_w = 0, scaled_h = 0;
} fg;
bool vkCmdPushDescriptorSetKHR = true;
std::atomic<bool> present_native_pq{false};
bool sharpens_3d = false, dlssg_active = false;
bool temporal_sharpens_3d() { return sharpens_3d; }
namespace dlssg { bool active() { return dlssg_active; } }
int framegen_row_now() { return opts.framegen; }
// The N64 Classic TV is off here (tests/test_n64_tv.py).
bool n64_tv_now(bool) { return false; }
bool init_tv() { return false; }
n64_rules::Look n64_look() { return {}; }
n64_rules::AnimFrame n64_anim() { return {}; }
void n64_screen_drawn(float, float, float) {}
VkImageView menu_tv_layer(VkCommandBuffer) { return VK_NULL_HANDLE; }
int n64_shown() { return 0; }
int pipe_calls = 0, sampler_calls = 0, image_calls = 0, dispatches = 0, blits = 0, logs = 0;
int destroyed_pipes = 0, destroyed_layouts = 0, destroyed_sets = 0, waits = 0, flushes = 0;
bool pipe_fail = false, sampler_fail = false, image_fail = false;
uint64_t next_handle = 100;
uint32_t made_w = 0, made_h = 0, dispatched_w = 0, dispatched_h = 0;
int made_usage = 0, made_format = 0, dispatched_mode = -1;
std::vector<uint64_t> dispatched_pipes;
float dispatched_sharp = -1, dispatched_x0 = -1, dispatched_x1 = -1;
int dispatched_side = -1;
VkImageView sampled_view = 0;
VkImageBlit last_blit;
bool make_pipe(Pipe& p, const uint32_t* code, size_t bytes, std::initializer_list<int> types, uint32_t push) {
    CHECK(bytes == sizeof FG_SCALE_COMP_SPV);
    const uint32_t tag = code[1];
    CHECK(tag == kFilter ? types.size() == 3 && push == 20 : types.size() == 2 && push == (tag == kColour ? 20u : 16u));
    CHECK(code[13] == sharpen_rules::kSpvRgba8 || code[13] == sharpen_rules::kSpvRgba16f);
    const uint64_t made = tag + (code[13] == sharpen_rules::kSpvRgba16f ? kPq : 0);
    CHECK(*types.begin() == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER && *(types.begin() + 1) == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
    ++pipe_calls; p.set = 1; p.layout = 2; p.pipe = pipe_fail ? 0 : made; return !pipe_fail;
}
int vkCreateSampler(int, const VkSamplerCreateInfo* s, void*, VkSampler* out) {
    CHECK(s->magFilter == s->minFilter && (s->magFilter == VK_FILTER_LINEAR || s->magFilter == VK_FILTER_NEAREST));
    ++sampler_calls; *out = sampler_fail ? 0 : s->magFilter == VK_FILTER_LINEAR ? 4 : 5; return sampler_fail ? -1 : VK_SUCCESS;
}
void vkDestroyPipeline(int, uint64_t, void*) { ++destroyed_pipes; }
void vkDestroyPipelineLayout(int, uint64_t, void*) { ++destroyed_layouts; }
void vkDestroyDescriptorSetLayout(int, uint64_t, void*) { ++destroyed_sets; }
void queue_flush_locked() { CHECK(dev.present_mu.held); ++flushes; }
void vkDeviceWaitIdle(int) {
    CHECK(dev.present_mu.held); // the real scaler must take the submit lock before waiting
    CHECK(flushes > waits); // upstream batching must be drained before waiting for idle
    ++waits;
}
// vk_replay.cpp's helper (it also takes the present queue's own lock, which this fixture has no queue for): drain, then idle
void device_wait_idle_locked() { queue_flush_locked(); vkDeviceWaitIdle(dev.device); }
void drop_img(Img& i) { i = {}; }
bool make_img(Img& i, uint32_t w, uint32_t h, int format, int usage) {
    CHECK(w && h && format == (present_native_pq ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_R8G8B8A8_UNORM));
    ++image_calls; made_w = w; made_h = h; made_format = format;
    if (usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) made_usage = usage; // the image the window is given
    if (image_fail) { image_fail = false; i.image = ++next_handle; return false; } // image made, view failed
    i.image = ++next_handle; i.view = ++next_handle; return true;
}
void to_general(int, VkImage image) { CHECK(image); }
void full_barrier(int) {}
void vkCmdBlitImage(int, VkImage src, int, VkImage dst, int, int count, const VkImageBlit* b, int filter) {
    CHECK(src == 11 && dst && count == 1 && filter == VK_FILTER_NEAREST);
    ++blits; last_blit = *b;
}
void pass(int, const Pipe& p, std::initializer_list<std::pair<VkImageView, VkSampler>> b,
          uint32_t w, uint32_t h, const void* data, uint32_t bytes) {
    const uint64_t tag = p.pipe % kPq;
    CHECK((p.pipe >= kPq) == present_native_pq && b.begin()->first && b.begin()->second == (tag == kRcas ? 5u : 4u));
    CHECK((b.begin() + 1)->first && !(b.begin() + 1)->second);
    ++dispatches; dispatched_pipes.push_back(tag); dispatched_w = w; dispatched_h = h;
    if (tag != kFilter) {
        CHECK(b.size() == 2 && bytes == (tag == kColour ? 20u : 16u));
        if (tag == kRcas) std::memcpy(&dispatched_sharp, static_cast<const char*>(data) + 8, 4);
        return;
    }
    CHECK(b.size() == 3 && bytes == 20 && (b.begin() + 2)->first && (b.begin() + 2)->second == 4);
    struct PC { int mode; float sharp; float x0, x1; int side; } pc;
    std::memcpy(&pc, data, sizeof pc);
    dispatched_mode = pc.mode; dispatched_sharp = pc.sharp;
    dispatched_side = pc.side; dispatched_x0 = pc.x0; dispatched_x1 = pc.x1;
    sampled_view = b.begin()->first;
}
void logf(const char* text, ...) {
    if (std::strncmp(text, "vk: upscale dispatched", 22)) return;
    CHECK(dispatches > 0); ++logs;
}
// PRODUCTION_FUNCTIONS
void reset() {
    scale = {}; fg = {}; opts = {}; wide_now = WideSides{}; dev.push_descriptor = true; vkCmdPushDescriptorSetKHR = true;
    pipe_calls = sampler_calls = image_calls = dispatches = blits = waits = flushes = 0;
    destroyed_pipes = destroyed_layouts = destroyed_sets = 0;
    pipe_fail = sampler_fail = image_fail = false;
    sharpens_3d = dlssg_active = false; present_native_pq = false; dispatched_pipes.clear();
}
VkImage draw(const int* crop = nullptr, uint32_t dw = 2560, uint32_t dh = 1440) {
    return framegen_scale(1, 12, 11, 2560, 1440, crop, dw, dh);
}
int main() {
    reset(); CHECK(!draw()); CHECK(pipe_calls == 0 && image_calls == 0 && dispatches == 0);
    opts.upscale = 1;
    CHECK(!framegen_scale(1, 0, 11, 2560, 1440, nullptr, 100, 100));
    CHECK(!framegen_scale(1, 12, 11, 0, 1440, nullptr, 100, 100));
    CHECK(!draw(nullptr, 0));
    const int bad[][4] = {{-1,0,10,10}, {2560,0,10,10}, {0,1440,10,10}};
    for (const auto& crop : bad) CHECK(!draw(crop));
    CHECK(pipe_calls == 0 && image_calls == 0);
    for (int mode : {1, 2, 0}) {
        reset(); opts.upscale = mode; opts.sharpness = mode ? 0 : 37;
        CHECK(!framegen_on() && !fg.init && !fg.thread_started);
        CHECK(draw()); // original FG-off implementation returns null here
        // (the filter, FSR 1's two passes and their samplers; the window's image and FSR 1's between them)
        CHECK(pipe_calls == 3 && sampler_calls == 2 && dispatches == 1 && image_calls == 2);
        CHECK(dispatched_mode == mode && dispatched_sharp == (mode ? 0.0f : 0.37f));
        CHECK(dispatched_w == 2560 && dispatched_h == 1440 && sampled_view == 12);
        CHECK(made_usage == (VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT));
        CHECK(draw()); CHECK(pipe_calls == 3 && sampler_calls == 2 && image_calls == 2);
        CHECK(!fg.init && !fg.thread_started && !framegen_on());
        opts.upscale = opts.sharpness = 0; CHECK(!draw());
        CHECK(dispatches == 2 && image_calls == 2 && pipe_calls == 3);
    }
    // (FSR 1 only where it enlarges: EASU alone, with RCAS after it when the Sharpness row asks; at 1:1 nothing to do)
    reset(); opts.upscale = 3; CHECK(!draw()); CHECK(dispatches == 0);
    CHECK(draw(nullptr, 3840, 2160)); CHECK(dispatched_pipes == std::vector<uint64_t>{kEasu});
    opts.sharpness = 37; CHECK(draw(nullptr, 3840, 2160));
    CHECK((dispatched_pipes == std::vector<uint64_t>{kEasu, kEasu, kRcas}) && dispatched_sharp == 0.37f);
    CHECK(draw(nullptr, 1920, 1080)); CHECK(dispatched_pipes.back() == kFilter && dispatched_mode == 1);
    // (the 3D sharpened before the HUD: not sharpened again here)
    reset(); opts.sharpness = 37; sharpens_3d = true; CHECK(!draw()); CHECK(dispatches == 0);
    opts.upscale = 1; CHECK(draw()); CHECK(dispatched_sharp == 0.0f);
    // (HDR Native's picture: the rgba16f builds and images; back to RGBA8 the images are made again)
    reset(); opts.upscale = 1; present_native_pq = true; CHECK(draw());
    CHECK(pipe_calls == 6 && made_format == VK_FORMAT_R16G16B16A16_SFLOAT && image_calls == 2);
    present_native_pq = false; CHECK(draw());
    CHECK(pipe_calls == 6 && made_format == VK_FORMAT_R8G8B8A8_UNORM && image_calls == 4);
    // (Colour vision correction after the filter, or alone; not over HDR Native's picture)
    reset(); opts.colour_vision = 1; CHECK(draw() == scale.cv_img.image && scale.cv_shown);
    CHECK(dispatched_pipes == std::vector<uint64_t>{kColour});
    opts.upscale = 1; CHECK(draw() == scale.cv_img.image);
    CHECK((dispatched_pipes == std::vector<uint64_t>{kColour, kFilter, kColour}));
    present_native_pq = true; CHECK(draw() == scale.scaled.image && !scale.cv_shown);
    // (ultrawide's menu sides alone run the pass, with the plain copy, and push the middle 16:9's edges)
    reset(); wide_now = WideSides{0.25f, 2}; CHECK(draw());
    CHECK(dispatches == 1 && dispatched_mode == 0 && dispatched_sharp == 0.0f);
    CHECK(dispatched_side == 2 && dispatched_x0 == 0.25f && dispatched_x1 == 0.75f);
    wide_now = WideSides{}; CHECK(!draw()); CHECK(dispatches == 1);
    // (the blurred sides: first the picture at 1/8, then the pass, which reads it)
    reset(); wide_now = WideSides{0.25f, 1}; CHECK(draw());
    CHECK(dispatches == 2 && dispatched_side == 1 && dispatched_x0 == 0.25f && dispatched_x1 == 0.75f);
    CHECK(image_calls == 3);
    reset(); opts.upscale = 1; opts.framegen = std::atoi(std::getenv("RX_VK_FRAMEGEN")) == 0 ? 2 : 0;
    CHECK(!framegen_on()); CHECK(draw()); CHECK(!fg.init && !fg.thread_started);
    opts.framegen = 2; CHECK(framegen_on() == (std::atoi(std::getenv("RX_VK_FRAMEGEN")) != 0));
    dlssg_active = true; CHECK(!framegen_on());
    reset(); opts.upscale = 1; pipe_fail = true;
    CHECK(!draw() && scale.failed && !fg.failed); CHECK(pipe_calls == 1 && sampler_calls == 0 && dispatches == 0);
    CHECK(destroyed_sets == 1 && destroyed_layouts == 1 && destroyed_pipes == 0);
    pipe_fail = false; CHECK(!draw() && pipe_calls == 1); // cached failure, no per-frame allocation loop
    reset(); opts.upscale = 2; sampler_fail = true;
    CHECK(!draw() && dispatches == 0 && image_calls == 0);
    CHECK(destroyed_sets == 1 && destroyed_layouts == 1 && destroyed_pipes == 1);
    reset(); opts.upscale = 1; dev.push_descriptor = false; CHECK(!draw()); CHECK(pipe_calls == 0);
    reset(); opts.upscale = 1; CHECK(draw());
    image_fail = true; CHECK(!draw(nullptr, 1920, 1080));
    CHECK(scale.scaled_w == 0 && scale.scaled_h == 0 && !scale.scaled.image);
    CHECK(draw()); CHECK(image_calls == 5 && dispatches == 2); // old size must allocate again after failure
    reset(); opts.upscale = 2;
    const int crop[] = {2500, 1400, 100, 100}; CHECK(draw(crop, 1920, 1080));
    CHECK(blits == 1 && last_blit.srcOffsets[1].x == 2560 && last_blit.srcOffsets[1].y == 1440);
    CHECK(last_blit.dstOffsets[1].x == 60 && last_blit.dstOffsets[1].y == 40 && sampled_view == scale.cropped.view);
    const int resized_crop[] = {0,0,1280,720}; image_fail = true; CHECK(!draw(resized_crop));
    CHECK(!scale.cropped.image && scale.cropped_w == 0 && scale.cropped_h == 0);
    CHECK(draw(crop, 1920, 1080)); CHECK(blits == 2 && !fg.init && !fg.thread_started);
    CHECK(logs == (std::getenv("RX_VK_UPSCALE_LOG") ? 1 : 0));
    std::puts("PASS: production scaler works independently, caches/retries safely, and leaves interpolation uninitialized");
}

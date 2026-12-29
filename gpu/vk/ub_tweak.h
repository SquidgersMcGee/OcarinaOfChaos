// RX_VK_UB_LOG=<program>,... and RX_VK_UB_SCALE=<program>:<stage>:<binding>:<word>:<factor>,... (vk_draw.cpp uniform_range)
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <tuple>
#include <vector>

namespace mkwvk {
struct UbScale {
    uint64_t key;
    int stage;
    unsigned binding;
    unsigned word;
    float factor;
};

inline std::vector<uint64_t> ub_log_parse(const char* e) {
    std::vector<uint64_t> keys;
    while (e && *e) {
        char* end = nullptr;
        const uint64_t k = strtoull(e, &end, 16);
        if (end == e) break;
        keys.push_back(k);
        e = *end == ',' ? end + 1 : end;
    }
    return keys;
}

inline std::vector<UbScale> ub_scale_parse(const char* e) {
    std::vector<UbScale> out;
    while (e && *e) {
        UbScale s{};
        char* end = nullptr;
        s.key = strtoull(e, &end, 16);
        if (end == e || *end != ':') break;
        s.stage = (int)strtol(end + 1, &end, 10);
        if (*end != ':') break;
        s.binding = (unsigned)strtoul(end + 1, &end, 10);
        if (*end != ':') break;
        s.word = (unsigned)strtoul(end + 1, &end, 10);
        if (*end != ':') break;
        s.factor = strtof(end + 1, &end);
        out.push_back(s);
        e = *end == ',' ? end + 1 : end;
    }
    return out;
}

template <class Changed>
inline bool ub_scale_apply(const std::vector<UbScale>& all, uint64_t key, int stage, unsigned binding, void* data, size_t size, Changed changed) {
    bool any = false;
    for (const UbScale& s : all) {
        if (s.key != key || s.stage != stage || s.binding != binding || size_t(s.word) * 4 + 4 > size) continue;
        auto* p = static_cast<unsigned char*>(data) + size_t(s.word) * 4;
        float v;
        std::memcpy(&v, p, 4);
        const float r = v * s.factor;
        std::memcpy(p, &r, 4);
        changed(s.word, v, r);
        any = true;
    }
    return any;
}

inline bool ub_scale_wants(const std::vector<UbScale>& all, uint64_t key, int stage, unsigned binding) {
    for (const UbScale& s : all)
        if (s.key == key && s.stage == stage && s.binding == binding) return true;
    return false;
}
}

// (Survivors) draws and dispatches by program in the presents around a map scroll, logged to find what the picture loses
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace mkwvk {
void logf(const char* fmt, ...);
int64_t texture_new_later();
void texture_stats(int64_t* uploads, int64_t* astc_gpu, int64_t* bytes_uploaded);
void texture_create_stats(int64_t* made, int64_t* made_ns, int64_t* later);
}

namespace scroll_watch {

constexpr int kBefore = 4, kAfter = 45;   // presents
constexpr uint64_t kDispatch = 1ull << 63;

struct Frame {
    std::unordered_map<uint64_t, uint32_t> by_prog;   // program key (kDispatch set: a dispatch) -> count
    int64_t occ_skips = 0;
    int64_t tex_made = 0, tex_later = 0, uploads = 0, upload_kb = 0;   // this present's
    uint32_t idx[2][3] = {};   // RX_VK_SCROLL_WATCH_IDX's two index counts: in the stream, condition on, counted by draw()
    std::unordered_map<uint64_t, uint32_t> idx_keys[2];   // those counted, by program key and idx_state (the top 8 bits)
    std::map<uint32_t, std::vector<uint32_t>> ubo;   // RX_VK_SCROLL_UBO: (want << 8 | slot) -> the buffer's words at the program's first use
    uint32_t ubo_done = 0;   // one bit a want
};

// what a program first drew into, or its first dispatch's size, in the watched presents
struct Desc {
    uint32_t w = 0, h = 0, layer = 0;
    int targets = 0, depth = 0, format = 0, mesh = 0, indirect = 0, indexed = 0, count = 0, instances = 0;
};

inline std::atomic<bool> counting{false};
inline std::mutex mu;
inline std::unordered_map<uint64_t, Desc> descs;
inline Frame now;
inline std::deque<Frame> frames;
inline int after = -1;   // presents since the scroll's; -1 none
inline int reports = 0;

inline void note(uint64_t key, bool dispatch, const Desc& d) {
    if (!counting.load(std::memory_order_relaxed)) return;
    std::lock_guard lk(mu);
    const uint64_t k = dispatch ? key | kDispatch : key;
    now.by_prog[k]++;
    descs.emplace(k, d);
}

// RX_VK_SCROLL_WATCH_IDX=<indices>,<indices>: indexed draws of those sizes, stage 0 in the stream, 1 condition on, 2 counted
inline int idx_slot(int count) {
    static const std::pair<int, int> want = [] {
        const char* e = getenv("RX_VK_SCROLL_WATCH_IDX");
        const char* c = e ? strchr(e, ',') : nullptr;
        return std::pair<int, int>{e ? atoi(e) : 0, c ? atoi(c + 1) : 0};
    }();
    return count <= 0 ? -1 : count == want.first ? 0 : count == want.second ? 1 : -1;
}
// depth test, depth write, Vulkan compare op, blend, colour written: the top 8 bits of a counted draw's key
inline uint64_t idx_state(bool dt, bool dw, int op, bool blend, bool colour) {
    return (uint64_t)(dt | dw << 1 | (op & 7) << 2 | blend << 5 | colour << 6 | 1 << 7) << 56;
}
inline void note_idx(int count, int stage, uint64_t key = 0) {
    if (!counting.load(std::memory_order_relaxed)) return;
    const int k = idx_slot(count);
    if (k < 0) return;
    std::lock_guard lk(mu);
    now.idx[k][stage]++;
    if (stage == 2) now.idx_keys[k][key]++;
}

// RX_VK_SCROLL_UBO=<program>:<stage>,...: those stages' uniform buffers, each present of the watch (stage 0 vertex, 1 fragment, 5 compute)
struct UboWant { uint64_t prog; int stage; };
inline const std::vector<UboWant>& ubo_wants() {
    static const std::vector<UboWant> v = [] {
        std::vector<UboWant> w;
        for (const char* q = getenv("RX_VK_SCROLL_UBO"); q && *q && w.size() < 32;) {
            char* end;
            const uint64_t k = strtoull(q, &end, 16);
            if (end == q || *end != ':') break;
            const int stage = (int)strtol(end + 1, &end, 10);
            w.push_back({k, stage});
            q = *end ? end + 1 : end;
        }
        return w;
    }();
    return v;
}
constexpr uint64_t kUboBytes = 0x3600;
template <class Bufs, class Read>
inline void note_ubo(uint64_t prog, int stage, const Bufs& bufs, Read&& read) {
    const auto& wants = ubo_wants();
    for (size_t i = 0; i < wants.size(); i++) {
        if (wants[i].prog != prog || wants[i].stage != stage) continue;
        {
            std::lock_guard lk(mu);
            if (now.ubo_done >> i & 1) return;
            now.ubo_done |= 1u << i;
        }
        std::map<uint32_t, std::vector<uint32_t>> got;
        for (uint32_t slot = 0; slot < 14; slot++) {
            const uint64_t n = std::min<uint64_t>(bufs[slot].size, kUboBytes) & ~3ull;
            if (!bufs[slot].addr || !n) continue;
            std::vector<uint32_t> w(n / 4);
            if (read(bufs[slot].addr, w.data(), n)) got[(uint32_t)(i << 8 | slot)] = std::move(w);
        }
        static bool asked;
        const char* word = getenv("RX_VK_SCROLL_UBO_WATCH");   // <want>:<slot>:<hex offset>: that word's guest address into HOS_WATCH's file, once
        const char* file = getenv("HOS_WATCH");
        if (word && file && *file && !asked) {
            char* end;
            const unsigned long wi = strtoul(word, &end, 10);
            const unsigned long slot = *end == ':' ? strtoul(end + 1, &end, 10) : 99;
            const uint64_t off = *end == ':' ? strtoull(end + 1, nullptr, 16) : 0;
            if (wi == i && slot < 14 && bufs[slot].addr) {
                asked = true;
                char tmp[600];
                snprintf(tmp, sizeof tmp, "%s.tmp", file);
                if (FILE* f = fopen(tmp, "w")) {
                    fprintf(f, "%llx\n", (unsigned long long)(bufs[slot].addr + off));
                    fclose(f);
                    std::rename(tmp, file);
                }
                mkwvk::logf("vk: scroll ubo: data watch asked on %llx (%016llx s%d u%lu +%llx, buffer at %llx size %llx)",
                            (unsigned long long)(bufs[slot].addr + off), (unsigned long long)prog, stage, slot, (unsigned long long)off,
                            (unsigned long long)bufs[slot].addr, (unsigned long long)bufs[slot].size);
            }
        }
        std::lock_guard lk(mu);
        for (auto& kv : got) now.ubo[kv.first] = std::move(kv.second);
        return;
    }
}

inline void start() {
    std::lock_guard lk(mu);
    if (after < 0 && reports < 8) after = 0;
}

inline uint32_t count_in(const Frame& f, uint64_t key) {
    const auto it = f.by_prog.find(key);
    return it == f.by_prog.end() ? 0 : it->second;
}

inline void report() {
    const int n = (int)frames.size(), first = n - kAfter - 1;
    char line[1600];
    for (int kind = 0; kind < 2; kind++) {
        int len = snprintf(line, sizeof line, "vk: scroll watch %d: %s a present, from %d:", reports, kind ? "dispatches" : "draws", -first);
        for (int i = 0; i < n && len < (int)sizeof line - 16; i++) {
            uint32_t all = 0;
            for (const auto& kv : frames[i].by_prog) all += (kv.first & kDispatch) == (kind ? kDispatch : 0) ? kv.second : 0;
            len += snprintf(line + len, sizeof line - len, "%s%u", i == first ? " |" : " ", all);
        }
        mkwvk::logf("%s", line);
    }
    for (int kind = 0; kind < 4; kind++) {
        static const char* const what[] = {"textures made", "new textures left for later (drawn with the stand-in)", "uploads", "upload KB"};
        int len = snprintf(line, sizeof line, "vk: scroll watch %d: %s a present:", reports, what[kind]);
        for (int i = 0; i < n && len < (int)sizeof line - 16; i++) {
            const Frame& f = frames[i];
            const int64_t v = kind == 0 ? f.tex_made : kind == 1 ? f.tex_later : kind == 2 ? f.uploads : f.upload_kb;
            len += snprintf(line + len, sizeof line - len, "%s%lld", i == first ? " |" : " ", (long long)v);
        }
        mkwvk::logf("%s", line);
    }
    for (int k = 0; k < 2; k++) {
        bool any = false;
        for (const Frame& f : frames) any |= f.idx[k][0] != 0;
        if (!any) continue;
        int len = snprintf(line, sizeof line, "vk: scroll watch %d: indexed draws of slot %d (stream/on/counted) a present:", reports, k);
        for (int i = 0; i < n && len < (int)sizeof line - 24; i++)
            len += snprintf(line + len, sizeof line - len, "%s%u/%u/%u", i == first ? " |" : " ", frames[i].idx[k][0], frames[i].idx[k][1],
                            frames[i].idx[k][2]);
        mkwvk::logf("%s", line);
        std::unordered_map<uint64_t, bool> ks;
        for (const Frame& f : frames)
            for (const auto& kv : f.idx_keys[k]) ks[kv.first] = true;
        for (const auto& kv : ks) {
            const uint32_t st = (uint32_t)(kv.first >> 56);
            len = snprintf(line, sizeof line, "vk: scroll watch %d:   slot %d by program ..%014llx (depth test %u write %u op %u, blend %u, colour %u):",
                           reports, k, (unsigned long long)(kv.first & 0xFFFFFFFFFFFFFFull), st & 1, st >> 1 & 1, st >> 2 & 7, st >> 5 & 1, st >> 6 & 1);
            for (int i = 0; i < n && len < (int)sizeof line - 16; i++) {
                const auto it = frames[i].idx_keys[k].find(kv.first);
                len += snprintf(line + len, sizeof line - len, "%s%u", i == first ? " |" : " ", it == frames[i].idx_keys[k].end() ? 0 : it->second);
            }
            mkwvk::logf("%s", line);
        }
    }
    {
        int len = snprintf(line, sizeof line, "vk: scroll watch %d: draws left out by an occlusion count a present:", reports);
        for (int i = 0; i < n && len < (int)sizeof line - 16; i++)
            len += snprintf(line + len, sizeof line - len, "%s%lld", i == first ? " |" : " ", (long long)frames[i].occ_skips);
        mkwvk::logf("%s", line);
    }
    struct Lost { uint64_t key; double missing; };
    std::vector<Lost> lost;
    std::unordered_map<uint64_t, bool> keys;
    for (const Frame& f : frames)
        for (const auto& kv : f.by_prog) keys[kv.first] = true;
    for (const auto& kv : keys) {
        double before = 0;
        for (int i = 0; i < first; i++) before += count_in(frames[i], kv.first);
        before = first > 0 ? before / first : 0;
        const double steady = std::min(before, (double)count_in(frames[n - 1], kv.first));
        double missing = 0;
        for (int i = first; i < n - 1; i++) missing += std::max(0.0, steady - count_in(frames[i], kv.first));
        if (missing > 0) lost.push_back({kv.first, missing});
    }
    std::sort(lost.begin(), lost.end(), [](const Lost& a, const Lost& b) { return a.missing > b.missing; });
    for (size_t k = 0; k < lost.size() && k < 24; k++) {
        const uint64_t key = lost[k].key;
        int len = snprintf(line, sizeof line, "vk: scroll watch %d: %s %016llx, %.0f fewer in all:", reports,
                           key & kDispatch ? "dispatch" : "draw", (unsigned long long)(key & ~kDispatch), lost[k].missing);
        for (int i = 0; i < n && len < (int)sizeof line - 16; i++)
            len += snprintf(line + len, sizeof line - len, "%s%u", i == first ? " |" : " ", count_in(frames[i], key));
        mkwvk::logf("%s", line);
        const auto it = descs.find(key);
        if (it == descs.end()) continue;
        const Desc& d = it->second;
        if (key & kDispatch)
            mkwvk::logf("vk: scroll watch %d:   dispatch %016llx: %u x %u x %u groups%s", reports, (unsigned long long)(key & ~kDispatch), d.w,
                        d.h, d.layer, d.indirect ? ", indirect" : "");
        else
            mkwvk::logf("vk: scroll watch %d:   draw %016llx: into %u x %u, %d colour targets (format %d), depth %s layer %u; %s%s%s, count %d, "
                        "instances %d",
                        reports, (unsigned long long)key, d.w, d.h, d.targets, d.format, d.depth ? "yes" : "no", d.layer, d.mesh ? "mesh " : "",
                        d.indirect ? "indirect " : "", d.indexed ? "indexed" : "vertices", d.count, d.instances);
    }
    {
        struct Gain { uint64_t key; uint32_t all; };
        std::vector<Gain> gain;
        for (const auto& kv : keys) {
            uint32_t before = 0, all = 0;
            for (int i = 0; i < n; i++) (i < first ? before : all) += count_in(frames[i], kv.first);
            if (!before && all) gain.push_back({kv.first, all});
        }
        std::sort(gain.begin(), gain.end(), [](const Gain& a, const Gain& b) { return a.all > b.all; });
        for (size_t k = 0; k < gain.size() && k < 40; k++) {
            const uint64_t key = gain[k].key;
            int len = snprintf(line, sizeof line, "vk: scroll watch %d: %s %016llx not used before, %u after:", reports,
                               key & kDispatch ? "dispatch" : "draw", (unsigned long long)(key & ~kDispatch), gain[k].all);
            for (int i = 0; i < n && len < (int)sizeof line - 16; i++)
                len += snprintf(line + len, sizeof line - len, "%s%u", i == first ? " |" : " ", count_in(frames[i], key));
            mkwvk::logf("%s", line);
        }
    }
    if (const char* sizes = getenv("RX_VK_SCROLL_TARGET")) {   // <w>x<h>,...: every program that draws into a target of that size
        int shown = 0;
        for (const auto& kv : descs) {
            const Desc& d = kv.second;
            char want[32];
            snprintf(want, sizeof want, "%ux%u", d.w, d.h);
            if ((kv.first & kDispatch) || !strstr(sizes, want) || shown++ >= 60) continue;
            int len = snprintf(line, sizeof line, "vk: scroll watch %d: into %s, draw %016llx (%d colour targets, format %d, depth %s, %s count %d x %d):", reports,
                               want, (unsigned long long)kv.first, d.targets, d.format, d.depth ? "yes" : "no", d.indexed ? "indexed" : "vertices", d.count,
                               d.instances);
            for (int i = 0; i < n && len < (int)sizeof line - 16; i++)
                len += snprintf(line + len, sizeof line - len, "%s%u", i == first ? " |" : " ", count_in(frames[i], kv.first));
            mkwvk::logf("%s", line);
        }
    }
    const auto& wants = ubo_wants();
    for (size_t wi = 0; wi < wants.size(); wi++) {
        std::vector<const std::vector<uint32_t>*> shown;
        for (uint32_t slot = 0; slot < 14; slot++) {
            const uint32_t id = (uint32_t)(wi << 8 | slot);
            std::vector<const std::vector<uint32_t>*> at(n, nullptr);
            const std::vector<uint32_t>* last = nullptr;
            size_t words = 0;
            for (int i = 0; i < n; i++) {
                const auto it = frames[i].ubo.find(id);
                if (it == frames[i].ubo.end()) continue;
                at[i] = last = &it->second, words = std::max(words, it->second.size());
            }
            if (!last) continue;
            bool same = false;
            for (const auto* o : shown) same = same || *o == *last;
            if (same) continue;
            shown.push_back(last);
            int rows = 0;
            for (size_t w = 0; w < words; w++) {
                bool have = false, differ = false;
                uint32_t v0 = 0;
                for (int i = 0; i < n; i++) {
                    if (!at[i] || w >= at[i]->size()) continue;
                    if (!have) v0 = (*at[i])[w], have = true;
                    else differ = differ || (*at[i])[w] != v0;
                }
                if (!differ || rows++ >= 700) continue;
                int len = snprintf(line, sizeof line, "vk: scroll ubo %d: %016llx s%d u%u +%04zx:", reports, (unsigned long long)wants[wi].prog,
                                   wants[wi].stage, slot, w * 4);
                for (int i = 0; i < n && len < (int)sizeof line - 24; i++) {
                    const char* gap = i == first ? " |" : " ";
                    if (!at[i] || w >= at[i]->size()) {
                        len += snprintf(line + len, sizeof line - len, "%s-", gap);
                        continue;
                    }
                    const uint32_t u = (*at[i])[w];
                    float f;
                    std::memcpy(&f, &u, 4);
                    const float a = f < 0 ? -f : f;
                    if (u == 0 || (a > 1e-7f && a < 1e8f)) len += snprintf(line + len, sizeof line - len, "%s%.6g", gap, f);
                    else len += snprintf(line + len, sizeof line - len, "%sx%08x", gap, u);
                }
                mkwvk::logf("%s", line);
            }
            mkwvk::logf("vk: scroll ubo %d: %016llx s%d u%u: %zu words, %d differ in the watch", reports, (unsigned long long)wants[wi].prog,
                        wants[wi].stage, slot, words, rows);
        }
    }
    reports++;
}

// each present: closes its counts; survivors: a tiled map plays (counting on); occ_skips_total: the replay's running count
inline void present(bool survivors, int64_t occ_skips_total) {
    static int64_t occ_last;
    const int64_t occ = occ_skips_total >= occ_last ? occ_skips_total - occ_last : occ_skips_total;
    occ_last = occ_skips_total;
    std::lock_guard lk(mu);
    if (!survivors && !counting.load(std::memory_order_relaxed) && after < 0) return;
    counting.store(survivors, std::memory_order_relaxed);
    now.occ_skips = occ;
    {
        static int64_t made_last, later_last, up_last, bytes_last;
        int64_t made, made_ns, later_c, up, astc, bytes;
        mkwvk::texture_create_stats(&made, &made_ns, &later_c);
        mkwvk::texture_stats(&up, &astc, &bytes);
        const int64_t later = mkwvk::texture_new_later() + later_c;
        now.tex_made = made - made_last, now.tex_later = later - later_last, now.uploads = up - up_last, now.upload_kb = (bytes - bytes_last) >> 10;
        made_last = made, later_last = later, up_last = up, bytes_last = bytes;
    }
    frames.push_back(std::move(now));
    now = Frame{};
    if (after < 0) {
        while ((int)frames.size() > kBefore) frames.pop_front();
        return;
    }
    if (after <= 14) mkwvk::logf("vk: scroll watch: present %d ended", after);
    if (after++ < kAfter) return;
    report();
    after = -1;
    frames.clear();
    descs.clear();
}

}  // namespace scroll_watch

#define salesman survivors_rig   // a copy of the Salesman's file reader and rasterizer, under its own name
#include "vk_salesman.inl"
#undef salesman

#include "survivors_select.h"
#include "vk_survivors_models.h"

namespace mkwvk::survivors_rig {
namespace {

constexpr int kMaxTexture = 1024;

struct Quats {
    int bone = -1;
    float q[4] = {0, 0, 0, 1};
    std::vector<float> frames, vals;   // (4 a key)
};
struct Skin {
    std::vector<uint16_t> idx;   // (8 a vertex)
    std::vector<float> wt;       // (8 a vertex)
};
struct Rig {
    Model md;
    Anim anim;
    std::vector<Quats> quats;
    std::vector<Skin> skins;   // (one a part)
    V3 lo, hi;
    V3 head;
};

void halve(Tex& t) {
    const int w = std::max(1, t.w / 2), h = std::max(1, t.h / 2);
    std::vector<unsigned char> o((size_t)w * h * 4);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            for (int c = 0; c < 4; c++) {
                const int x1 = std::min(2 * x + 1, t.w - 1), y1 = std::min(2 * y + 1, t.h - 1);
                o[((size_t)y * w + x) * 4 + c] = (unsigned char)((t.rgba[((size_t)2 * y * t.w + 2 * x) * 4 + c] + t.rgba[((size_t)2 * y * t.w + x1) * 4 + c] +
                                                                  t.rgba[((size_t)y1 * t.w + 2 * x) * 4 + c] + t.rgba[((size_t)y1 * t.w + x1) * 4 + c] + 2) >> 2);
            }
    t.w = w, t.h = h, t.rgba = std::move(o);
}

int nearest(const Tex& t, float u, float v, int c) {
    const int x = std::clamp((int)(u * t.w), 0, t.w - 1), y = std::clamp((int)(v * t.h), 0, t.h - 1);
    return t.rgba[((size_t)y * t.w + x) * 4 + c];
}

Tex eye_picture(const Tex& iris, const Tex& sclera, const Tex& mask) {
    constexpr float kIrisScale = 2.6f, kMaskScale = 1.9f;   // the maps' widths across the eye
    Tex o;
    o.w = sclera.w, o.h = sclera.h;
    o.rgba.assign((size_t)o.w * o.h * 4, 255);
    for (int y = 0; y < o.h; y++)
        for (int x = 0; x < o.w; x++) {
            const float u = (x + 0.5f) / o.w, v = (y + 0.5f) / o.h;
            const float m = nearest(mask, 0.5f + (u - 0.5f) * kMaskScale, 0.5f + (v - 0.5f) * kMaskScale, 0) / 255.0f;
            for (int c = 0; c < 3; c++) {
                const int s = nearest(sclera, u, v, c), i = nearest(iris, 0.5f + (u - 0.5f) * kIrisScale, 0.5f + (v - 0.5f) * kIrisScale, c);
                o.rgba[((size_t)y * o.w + x) * 4 + c] = (unsigned char)std::clamp(s + (i - s) * m + 0.5f, 0.0f, 255.0f);
            }
        }
    return o;
}

std::vector<std::string> material_textures(const Bytes& b, const std::string& material) {
    std::vector<std::string> out;
    const uint64_t fmdl = b.u64(0x28), mata = b.u64(fmdl + 0x38);
    for (int i = 0, n = b.u16(fmdl + 0x6c); i < n; i++) {
        const uint64_t f = mata + 0xb0 * i;
        if (b.str(b.u64(f + 8)) != material) continue;
        const uint64_t tp = b.u64(f + 0x20);
        for (int k = 0; k < 16; k++) {
            const std::string t = b.str(b.u64(tp + 8 * k));
            if (t.empty()) break;
            out.push_back(t);
        }
    }
    return out;
}

int lanes(uint32_t fmt) {
    switch (fmt >> 8) {
    case 0x02: case 0x0a: return 1;
    case 0x09: case 0x12: return 2;
    default: return 4;
    }
}
bool skipped(const std::string& m) {
    return m.find("EyeShadow") != std::string::npos || m.find("Eye_Outer") != std::string::npos || m.find("Teeth") != std::string::npos;
}
/// The parts' bones and weights, up to 8 a vertex (parse_model keeps 4, and 8-bit bones)
void read_skins(const Bytes& b, Rig& r) {
    Model& md = r.md;
    r.skins.resize(md.parts.size());
    const uint64_t data = b.u64(0x170), fmdl = b.u64(0x28), sha = b.u64(fmdl + 0x28), mata = b.u64(fmdl + 0x38);
    const int nsh = b.u16(fmdl + 0x6a), nmat = b.u16(fmdl + 0x6c);
    size_t at_part = 0;
    for (int i = 0; i < nsh && at_part < md.parts.size(); i++) {
        const uint64_t sh = sha + 0x60 * i, vb = b.u64(sh + 0x10);
        const int mi = b.u16(sh + 0x52);
        if (mi >= nmat || skipped(b.str(b.u64(mata + 0xb0 * mi + 8)))) continue;
        Part& pt = md.parts[at_part];
        Skin& sk = r.skins[at_part];
        const uint32_t vc = b.u32(vb + 0x50);
        if (vc != pt.pos.size()) continue;
        at_part++;
        sk.idx.assign((size_t)vc * 8, 0), sk.wt.assign((size_t)vc * 8, 0);
        uint64_t starts[8] = {}, strides[8] = {}, at = data + b.u32(vb + 0x48);
        for (int k = 0, nbuf = b.u8(vb + 0x4d); k < nbuf && k < 8; k++) {
            starts[k] = at, strides[k] = b.u32(b.u64(vb + 0x38) + 0x10 * k);
            at += (b.u32(b.u64(vb + 0x30) + 0x10 * k) + 7) & ~7ull;
        }
        for (int k = 0, na = b.u8(vb + 0x4c); k < na; k++) {
            const uint64_t a = b.u64(vb + 8) + 0x10 * k;
            const std::string nm = b.str(b.u64(a));
            const uint32_t fmt = b.u32(a + 8), off = b.u16(a + 0xc), bi = b.u16(a + 0xe);
            if (bi >= 8 || nm.size() != 3 || nm[0] != '_' || (nm[2] != '0' && nm[2] != '1')) continue;
            if (nm[1] != 'i' && nm[1] != 'w' && nm != "_p0" && nm != "_n0") continue;
            const bool wide = fmt >> 8 == 0x0a || fmt >> 8 == 0x12 || fmt >> 8 == 0x15;
            const int first = nm[2] == '1' ? 4 : 0;
            for (uint32_t v = 0; v < vc; v++) {
                const uint64_t p = starts[bi] + strides[bi] * v + off;
                if (nm == "_p0") pt.pos[v] = {attr_num(b, p, fmt, 0), attr_num(b, p, fmt, 1), attr_num(b, p, fmt, 2)};
                else if (nm == "_n0") pt.nrm[v] = norm({attr_num(b, p, fmt, 0), attr_num(b, p, fmt, 1), attr_num(b, p, fmt, 2)});
                else for (int c = 0; c < lanes(fmt); c++) {
                    if (nm[1] == 'i') sk.idx[(size_t)v * 8 + first + c] = wide ? b.u16(p + 2 * c) : b.u8(p + c);
                    else sk.wt[(size_t)v * 8 + first + c] = attr_num(b, p, fmt, c);
                }
            }
        }
        for (uint32_t v = 0; v < vc; v++) {
            float* const w = &sk.wt[(size_t)v * 8];
            if (pt.skin == 1) {
                const int k = sk.idx[(size_t)v * 8];
                if (k < (int)md.m2b.size() && md.m2b[k] < (int)md.bones.size())
                    pt.pos[v] = xform(md.bones[md.m2b[k]].W, pt.pos[v]), pt.nrm[v] = norm(xdir(md.bones[md.m2b[k]].W, pt.nrm[v]));
                w[0] = 1;
                continue;
            }
            float sum = 0;
            for (int c = pt.skin; c < 8; c++) w[c] = 0;
            for (int c = 0; c < 8; c++) sum += w[c];
            for (int c = 0; c < 8; c++) w[c] = sum > 0 ? w[c] / sum : c == 0 ? 1.0f : 0.0f;
        }
    }
}

/// The tracks whose rotation is a quaternion (flag 0x1000), taken out of the Euler ones
void read_quats(const Bytes& b, const char* name, Rig& r) {
    for (size_t at = 0; at + 0x50 < b.d.size(); at += 4) {
        if (memcmp(&b.d[at], "FSKA", 4) || b.str(b.u64(at + 8)) != name) continue;
        for (int i = 0, n = b.u16(at + 0x4c); i < n; i++) {
            const uint64_t o = b.u64(at + 0x28) + 0x38 * i;
            const uint32_t fl = b.u32(o + 0x28);
            if ((fl & 0x1010) != 0x1010) continue;
            Quats q;
            const std::string bn = b.str(b.u64(o));
            for (size_t k = 0; k < r.md.bones.size(); k++)
                if (r.md.bones[k].name == bn) { q.bone = (int)k; break; }
            if (q.bone < 0) continue;
            const uint64_t base = b.u64(o + 0x10) + (fl & 0x08 ? 12 : 0);
            for (int k = 0; k < 4; k++) q.q[k] = b.f32(base + 4 * k);
            for (int k = 0, nc = b.u8(o + 0x2e); k < nc; k++) {
                const uint64_t c = b.u64(o + 8) + 0x30 * k, fr = b.u64(c), ky = b.u64(c + 8);
                const int cfl = b.u16(c + 0x10), nk = b.u16(c + 0x12);
                if (b.u32(c + 0x14) != 0x20 || !(cfl & 0x80) || (cfl >> 2 & 3)) continue;
                for (int j = 0; j < nk; j++) {
                    q.frames.push_back((cfl & 3) == 2 ? (float)b.u8(fr + j) : (cfl & 3) == 1 ? b.s16(fr + 2 * j) / 32.0f : b.f32(fr + 4 * j));
                    for (int e = 0; e < 4; e++) q.vals.push_back(b.f32(ky + 16 * j + 4 * e));
                }
            }
            r.quats.push_back(std::move(q));
        }
        return;
    }
}
void quat_at(const Quats& t, float frame, float out[4]) {
    const size_t n = t.frames.size();
    memcpy(out, t.q, sizeof t.q);
    if (n) {
        size_t i = 0;
        while (i + 2 < n && t.frames[i + 1] < frame) i++;
        const size_t j = std::min(i + 1, n - 1);
        const float d = t.frames[j] - t.frames[i], u = d > 0 ? std::clamp((frame - t.frames[i]) / d, 0.0f, 1.0f) : 0;
        const float *a = &t.vals[i * 4], *c = &t.vals[j * 4];
        const float sign = a[0] * c[0] + a[1] * c[1] + a[2] * c[2] + a[3] * c[3] < 0 ? -1.0f : 1.0f;
        for (int k = 0; k < 4; k++) out[k] = a[k] * (1 - u) + c[k] * sign * u;
    }
    const float l = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
    for (int k = 0; k < 4; k++) out[k] = l > 1e-6f ? out[k] / l : k == 3;
}

void pose(const Rig& r, float secs, std::vector<M4>& W, std::vector<M4>& S) {
    const Model& md = r.md;
    std::vector<Local> L;
    rest_locals(md, L);
    if (!r.anim.tracks.empty()) apply(md, r.anim, secs, L, -1, false);
    const float frame = std::fmod(secs * 30, r.anim.frames);
    std::vector<const Quats*> turned(md.bones.size());
    for (const Quats& q : r.quats) turned[q.bone] = &q;
    W.resize(md.bones.size());
    for (size_t i = 0; i < md.bones.size(); i++) {
        const Bone& b = md.bones[i];
        float q[4] = {b.r[0], b.r[1], b.r[2], b.r[3]};
        if (turned[i]) quat_at(*turned[i], frame, q);
        const M4 m = b.euler && !turned[i] ? srt(L[i].s, L[i].r, L[i].t) : quat_m(L[i].s, q, L[i].t);
        W[i] = b.parent >= 0 ? mul(W[b.parent], m) : m;
    }
    S.resize(md.m2b.size());
    for (size_t k = 0; k < md.m2b.size(); k++) {
        const int bone = md.m2b[k] < (int)md.bones.size() ? md.m2b[k] : 0;
        S[k] = (int)k < md.nsmooth ? mul(W[bone], md.inv[k]) : mul(W[bone], inverse_affine(md.bones[bone].W));
    }
}

void skinned(const Part& pt, const Skin& sk, const std::vector<M4>& S, std::vector<V3>& P, std::vector<V3>& N, size_t from = 0, size_t to = SIZE_MAX) {
    to = std::min(to, pt.pos.size());
    for (size_t v = from; v < to; v++) {
        if (!pt.skin || S.empty() || sk.wt.empty()) { P[v] = pt.pos[v], N[v] = pt.nrm[v]; continue; }
        V3 p{}, q{};
        for (int c = 0; c < 8; c++) {
            const float w = sk.wt[v * 8 + c];
            if (w <= 0) continue;
            const M4& m = S[std::min<size_t>(sk.idx[v * 8 + c], S.size() - 1)];
            p = p + xform(m, pt.pos[v]) * w, q = q + xdir(m, pt.nrm[v]) * w;
        }
        P[v] = p, N[v] = norm(q);
    }
}

std::unique_ptr<Rig> load_rig(const game_font::Reader& rd, const SurvivorsChoice& c, std::string* why) {
    auto r = std::make_unique<Rig>();
    Bytes mb;
    if (!rd.read_packed((std::string("Model/") + c.model + "." + c.model + ".bfres.zs").c_str(), mb.d)) { *why = "its model is not in the game files"; return nullptr; }
    if (!parse_model(mb, r->md, why)) return nullptr;
    read_skins(mb, *r);
    std::vector<std::pair<std::string, Tex*>> got;
    auto texture = [&](const std::string& n, int widest) -> Tex* {
        if (n.empty()) return nullptr;
        for (auto& g : got)
            if (g.first == n) return g.second;
        std::vector<unsigned char> raw;
        auto t = std::make_unique<Tex>();
        if (!rd.read_packed(("Tex/" + n + ".bntx.zs").c_str(), raw) || !bntx_first(raw, *t)) { got.emplace_back(n, nullptr); return nullptr; }
        while (t->w > widest || t->h > widest) halve(*t);
        Tex* p = t.get();
        r->md.texes.push_back(std::move(t));
        got.emplace_back(n, p);
        return p;
    };
    const auto names = part_textures(mb, r->md);
    auto has = [](const std::string& s, const char* t) { return s.find(t) != std::string::npos; };
    std::vector<Part> kept;
    std::vector<Skin> kept_skins;
    float hair_tint[3] = {0.3f, 0.2f, 0.1f};
    for (size_t i = 0; i < names.size(); i++) {
        if (!has(r->md.parts[i].material, "Hair")) continue;
        const Tex* t = texture(names[i].first, kMaxTexture);
        if (!t) t = texture("Mt_Hairs_Player_Adult_Alb", kMaxTexture);
        if (!t) continue;
        double sum[3] = {}, count = 0;
        for (size_t p = 0; p + 3 < t->rgba.size(); p += 4)
            if (t->rgba[p + 3] > 128) count++, sum[0] += lin_lut[t->rgba[p]], sum[1] += lin_lut[t->rgba[p + 1]], sum[2] += lin_lut[t->rgba[p + 2]];
        for (int c = 0; c < 3 && count > 0; c++) hair_tint[c] = (float)(sum[c] / count);
        break;
    }
    for (size_t i = 0; i < r->md.parts.size(); i++) {
        Part& p = r->md.parts[i];
        if (has(p.material, "Eye_Shadow")) continue;
        const bool hair = has(p.material, "Hair");
        if (has(p.material, "Eye_Inner")) {
            Tex *iris = nullptr, *sclera = nullptr, *mask = nullptr;
            for (const std::string& t : material_textures(mb, p.material)) {
                if (!iris && has(t, "Iris") && has(t, "_Alb")) iris = texture(t, 512);
                else if (!sclera && has(t, "Sclera") && has(t, "_Alb")) sclera = texture(t, 512);
                else if (!mask && has(t, "Mask") && has(t, "_Gn3")) mask = texture(t, 512);
            }
            if (iris && sclera && mask) {
                r->md.texes.push_back(std::make_unique<Tex>(eye_picture(*iris, *sclera, *mask)));
                p.alb = r->md.texes.back().get();
            }
        }
        if (!p.alb) p.alb = texture(names[i].first, kMaxTexture);
        if (!p.alb && hair) p.alb = texture("Mt_Hairs_Player_Adult_Alb", kMaxTexture);
        p.ao = texture(names[i].second, 512);
        if (hair || has(p.material, "Eyelash") || has(p.material, "Eyebrow")) p.mode = 1, p.both = true;
        if (getenv("SURVIVORS_MODELS_LIST"))
            logf("part %s mode %d tris %zu alb %s (%s)", p.material.c_str(), p.mode, p.tri.size() / 3, names[i].first.c_str(), p.alb ? "read" : "none");
        if (has(p.material, "Eyebrow") && has(names[i].first, "_CmnTex_")) memcpy(p.tint, hair_tint, sizeof hair_tint);
        if (has(p.material, "Petticoat")) p.depth_bias = 0.004f;
        else if (has(p.material, "Skin")) p.depth_bias = 0.0025f;
        if (has(p.material, "Eyelash")) p.tint[0] = p.tint[1] = p.tint[2] = 0.08f;
        if (p.alb) kept.push_back(std::move(p)), kept_skins.push_back(std::move(r->skins[i]));
    }
    r->skins = std::move(kept_skins);
    r->md.parts = std::move(kept);
    Bytes ab;
    if (!rd.read_packed((std::string("Model/") + c.anim_file + ".anim.bfres.zs").c_str(), ab.d) || !parse_anim(ab, c.anim, r->md, r->anim))
        logf("survivors: %s: the animation %s was not found", c.name, c.anim);
    read_quats(ab, c.anim, *r);
    std::vector<M4> W, S;
    pose(*r, 0, W, S);
    std::vector<V3> P, N;
    r->lo = {1e9f, 1e9f, 1e9f}, r->hi = {-1e9f, -1e9f, -1e9f};
    for (size_t i = 0; i < r->md.parts.size(); i++) {
        P.resize(r->md.parts[i].pos.size()), N.resize(P.size());
        skinned(r->md.parts[i], r->skins[i], S, P, N);
        for (const V3& v : P) {
            r->lo = {std::min(r->lo.x, v.x), std::min(r->lo.y, v.y), std::min(r->lo.z, v.z)};
            r->hi = {std::max(r->hi.x, v.x), std::max(r->hi.y, v.y), std::max(r->hi.z, v.z)};
        }
    }
    if (r->md.parts.empty() || r->hi.y <= r->lo.y) { *why = "its model has nothing to draw"; return nullptr; }
    r->head = {0, r->hi.y * 0.88f, 0};
    if (r->md.head >= 0) r->head = {W[r->md.head].at(0, 3), W[r->md.head].at(1, 3), W[r->md.head].at(2, 3)};
    return r;
}

void draw_rig(const Rig& r, float secs, float yaw, bool portrait, int w, int h, Frame& out) {
    std::vector<M4> W, S;
    pose(r, secs, W, S);
    const float tall = r.hi.y - r.lo.y;
    V3 target{(r.lo.x + r.hi.x) * 0.5f, (r.lo.y + r.hi.y) * 0.5f, (r.lo.z + r.hi.z) * 0.5f};
    float half = tall * 0.5f * 1.14f, half_w = std::min(std::max(r.hi.x - r.lo.x, r.hi.z - r.lo.z) * 0.5f, tall * 0.42f);
    if (portrait) {
        const float crown = r.hi.y - r.head.y;
        target = {r.head.x, r.head.y + std::min(tall * 0.035f, crown * 0.3f), r.head.z}, half = half_w = std::max(tall * 0.115f, crown * 0.85f);
    }
    constexpr float kFov = 24;   // degrees
    half = std::max(half, half_w * h / std::max(1, w));
    const float d = half / std::tan(kFov * 3.14159265f / 360);
    const V3 eye{target.x + std::sin(yaw) * d, target.y + half * 0.12f, target.z + std::cos(yaw) * d};
    const int ss = 2;
    Raster rs;
    rs.begin(w * ss, h * ss, eye, target, kFov);
    const auto& parts = r.md.parts;
    std::vector<std::vector<Raster::SV>> sv(parts.size());
    const int bands = std::clamp((int)cpu_count() / 2, 1, 12);
    std::atomic<size_t> next{0};
    auto side_by_side = [&](auto&& work) {
        std::vector<std::thread> th;
        for (int b = 0; b < bands; b++) th.emplace_back([&, b] { work(b); });
        for (std::thread& t : th) t.join();
    };
    constexpr size_t kChunk = 4096;   // vertices
    std::vector<std::vector<V3>> P(parts.size()), N(parts.size());
    std::vector<std::pair<size_t, size_t>> chunks;
    for (size_t i = 0; i < parts.size(); i++) {
        const size_t n = parts[i].pos.size();
        P[i].resize(n), N[i].resize(n), sv[i].resize(n);
        for (size_t v = 0; v < n; v += kChunk) chunks.emplace_back(i, v);
    }
    side_by_side([&](int) {
        for (size_t k; (k = next++) < chunks.size();) {
            const auto [i, from] = chunks[k];
            const size_t to = std::min(from + kChunk, parts[i].pos.size());
            skinned(parts[i], r.skins[i], S, P[i], N[i], from, to);
            for (size_t v = from; v < to; v++) sv[i][v] = rs.project(P[i][v], N[i][v], parts[i].uv[v * 2], parts[i].uv[v * 2 + 1]);
        }
    });
    std::vector<V3> all;
    for (const auto& part : sv)
        for (const Raster::SV& v : part) all.push_back(v.p);
    rs.shadow_begin(all);
    for (size_t i = 0; i < parts.size(); i++) {
        if (parts[i].mode == 1) continue;
        const auto& t = parts[i].tri;
        for (size_t k = 0; k + 2 < t.size(); k += 3) rs.shadow_tri(sv[i][t[k]].p, sv[i][t[k + 1]].p, sv[i][t[k + 2]].p);
    }
    constexpr int kStrip = 48;   // rows
    std::atomic<int> row{0};
    side_by_side([&](int) {
        for (int y; (y = row.fetch_add(kStrip)) < rs.H;)
            for (size_t i = 0; i < parts.size(); i++) rs.part(parts[i], sv[i], 1, y, std::min(y + kStrip, rs.H));
    });
    rs.resolve(ss, out);
}

constexpr const char* kItemFiles[survivors_models::kItems] = {
    "Obj_Heart_Container.Obj_Heart_Container", "Obj_ShadowTemple_RotateBlade_A.Obj_ShadowTemple_RotateBlade_A_01",
    "Obj_RollingRock_A.Obj_RollingRock_A_01", "Weapon_Sword_Kokiri.Weapon_Sword_Kokiri"};

struct Arc {
    std::vector<float> pos, uv, col;
    std::vector<uint32_t> idx;
    Tex streak, cloud;
};

bool load_spin_arc(const game_font::Reader& rd, Arc& a, std::string* why) {
    Bytes f;
    if (!rd.read_packed("Effect/static.Nin_Ounce_NVN2.vsetb.byml.zs", f.d)) { *why = "the effect file is not in the game files"; return false; }
    auto find = [&](const char* s, size_t n) { return (uint64_t)(std::search(f.d.begin(), f.d.end(), s, s + n) - f.d.begin()); };
    static const char kName[] = "\0Glow_Shape_Attack_00_FullCh";   // the spin attack's mesh (Ply_Attack_Rotation_00 MainEffect)
    const uint64_t base = find("BFFH", 4), name = find(kName, sizeof kName);
    if (base >= f.d.size() || name >= f.d.size() || name < base) { *why = "the spin effect's mesh is not in the effect file"; return false; }
    const uint64_t want = name + 1 - base;
    for (uint64_t r = base; r + 0x78 <= f.d.size(); r += 8) {
        if (f.u64(r) != want) continue;
        const uint32_t nv = f.u32(r + 0x10), ni = f.u32(r + 0x14);
        auto list = [&](uint64_t at, uint32_t n) { return f.u32(at + 8) == n && f.u32(at + 12) == 4 && f.ok(base + f.u64(at), 4ull * n); };
        if (!nv || !ni || !list(r + 0x28, ni) || !list(r + 0x48, nv * 3) || !list(r + 0x58, nv * 2) || !list(r + 0x68, nv * 4)) continue;
        auto floats = [&](uint64_t at, uint32_t n, std::vector<float>& out) {
            out.resize(n);
            for (uint32_t i = 0; i < n; i++) out[i] = f.f32(base + f.u64(at) + 4 * i);
        };
        floats(r + 0x48, nv * 3, a.pos), floats(r + 0x58, nv * 2, a.uv), floats(r + 0x68, nv * 4, a.col);
        a.idx.resize(ni);
        for (uint32_t i = 0; i < ni; i++) a.idx[i] = std::min(f.u32(base + f.u64(r + 0x28) + 4 * i), nv - 1);
        std::vector<unsigned char> raw;
        if (!rd.read_packed("Tex/Glow_Shape_Attack_00_Fi.bntx.zs", raw) || !bntx_first(raw, a.streak) ||
            !rd.read_packed("Tex/Noise_Cloud_02_Fi.bntx.zs", raw) || !bntx_first(raw, a.cloud)) { *why = "the spin effect's textures are not in the game files"; return false; }
        return true;
    }
    *why = "the spin effect's mesh record was not found";
    return false;
}

void draw_arc_under(const Arc& a, Frame& f) {
    const int S = f.w, n = (int)a.pos.size() / 3;
    const float pitch = 55 * 3.14159265f / 180;
    std::vector<float> px(n), py(n), acc((size_t)S * S, 0);
    for (int i = 0; i < n; i++) {
        const float y2 = a.pos[3 * i + 1] * std::cos(pitch) - a.pos[3 * i + 2] * std::sin(pitch);
        px[i] = (a.pos[3 * i] * 0.92f + 0.5f) * S, py[i] = (0.5f - y2 * 0.92f - 0.08f) * S;
    }
    auto texel = [](const Tex& t, float u, float v) {
        const int x = ((int)std::floor(u * t.w) % t.w + t.w) % t.w, y = ((int)std::floor(v * t.h) % t.h + t.h) % t.h;
        return t.rgba[((size_t)y * t.w + x) * 4] / 255.0f;
    };
    for (size_t k = 0; k + 2 < a.idx.size(); k += 3) {
        const uint32_t i0 = a.idx[k], i1 = a.idx[k + 1], i2 = a.idx[k + 2];
        const float x0 = px[i0], y0 = py[i0], x1 = px[i1], y1 = py[i1], x2 = px[i2], y2 = py[i2];
        const float d = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
        if (std::fabs(d) < 1e-9f) continue;
        const int ya = std::max(0, (int)std::min({y0, y1, y2})), yb = std::min(S - 1, (int)std::max({y0, y1, y2}));
        const int xa = std::max(0, (int)std::min({x0, x1, x2})), xb = std::min(S - 1, (int)std::max({x0, x1, x2}));
        for (int y = ya; y <= yb; y++)
            for (int x = xa; x <= xb; x++) {
                const float X = x + 0.5f, Y = y + 0.5f;
                const float w1 = ((X - x0) * (y2 - y0) - (x2 - x0) * (Y - y0)) / d, w2 = ((x1 - x0) * (Y - y0) - (X - x0) * (y1 - y0)) / d, w0 = 1 - w1 - w2;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                auto mix = [&](const std::vector<float>& s, int stride, int c) { return w0 * s[i0 * stride + c] + w1 * s[i1 * stride + c] + w2 * s[i2 * stride + c]; };
                const float u = mix(a.uv, 2, 0), v = mix(a.uv, 2, 1);
                acc[(size_t)y * S + x] += mix(a.col, 4, 3) * mix(a.col, 4, 0) * (0.35f * texel(a.cloud, u, v) + 0.9f * texel(a.streak, u, v) + 0.12f);
            }
    }
    for (size_t p = 0; p < acc.size(); p++) {
        const float g = std::min(1.0f, acc[p]), aa = std::min(1.0f, g * 1.3f);
        const float arc[3] = {std::min(1.0f, 0.45f + 0.55f * g), std::min(1.0f, 0.75f + 0.25f * g), 1.0f};
        unsigned char* o = &f.rgba[p * 4];
        const float sa = o[3] / 255.0f, oa = sa + aa * (1 - sa);
        for (int c = 0; c < 3; c++) o[c] = oa > 0 ? (unsigned char)std::clamp((o[c] * sa + arc[c] * 255 * aa * (1 - sa)) / oa + 0.5f, 0.0f, 255.0f) : 0;
        o[3] = (unsigned char)std::clamp(oa * 255 + 0.5f, 0.0f, 255.0f);
    }
}

void recenter(Frame& f) {
    int x0 = f.w, y0 = f.h, x1 = -1, y1 = -1;
    double sum = 0, sx = 0, sy = 0;
    for (int y = 0; y < f.h; y++)
        for (int x = 0; x < f.w; x++) {
            const int a = f.rgba[((size_t)y * f.w + x) * 4 + 3];
            sum += a, sx += (double)x * a, sy += (double)y * a;
            if (a > 8) x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
        }
    if (x1 < 0) return;
    const int dx = std::clamp((int)std::lround((f.w - 1) * 0.5 - sx / sum), -x0, f.w - 1 - x1);
    const int dy = std::clamp((int)std::lround((f.h - 1) * 0.5 - sy / sum), -y0, f.h - 1 - y1);
    std::vector<unsigned char> out(f.rgba.size(), 0);
    for (int y = 0; y < f.h; y++)
        for (int x = 0; x < f.w; x++) {
            const int sx = x - dx, sy = y - dy;
            if (sx >= 0 && sy >= 0 && sx < f.w && sy < f.h) memcpy(&out[((size_t)y * f.w + x) * 4], &f.rgba[((size_t)sy * f.w + sx) * 4], 4);
        }
    f.rgba = std::move(out);
}

std::unique_ptr<Rig> load_item(const game_font::Reader& rd, const char* file, std::string* why) {
    auto r = std::make_unique<Rig>();
    Bytes mb;
    if (!rd.read_packed((std::string("Model/") + file + ".bfres.zs").c_str(), mb.d)) { *why = "its model is not in the game files"; return nullptr; }
    if (!parse_model(mb, r->md, why)) return nullptr;
    read_skins(mb, *r);
    std::vector<std::pair<std::string, Tex*>> got;
    auto texture = [&](const std::string& n) -> Tex* {
        if (n.empty()) return nullptr;
        for (auto& g : got)
            if (g.first == n) return g.second;
        std::vector<unsigned char> raw;
        auto t = std::make_unique<Tex>();
        if (!rd.read_packed(("Tex/" + n + ".bntx.zs").c_str(), raw) || !bntx_first(raw, *t)) { got.emplace_back(n, nullptr); return nullptr; }
        while (t->w > 512 || t->h > 512) halve(*t);
        Tex* p = t.get();
        r->md.texes.push_back(std::move(t));
        got.emplace_back(n, p);
        return p;
    };
    const auto names = part_textures(mb, r->md);
    std::vector<Part> kept;
    std::vector<Skin> kept_skins;
    for (size_t i = 0; i < r->md.parts.size(); i++) {
        Part& p = r->md.parts[i];
        p.alb = texture(names[i].first), p.ao = texture(names[i].second), p.emis = texture(p.material + "_Emm");
        if (p.material == "Mt_Heart_Container") p.tint[0] = 1.0f, p.tint[1] = 0.1f, p.tint[2] = 0.12f;   // the game's shader colours it, not a texture
        if (p.alb) kept.push_back(std::move(p)), kept_skins.push_back(std::move(r->skins[i]));
    }
    r->skins = std::move(kept_skins);
    r->md.parts = std::move(kept);
    std::vector<M4> W, S;
    pose(*r, 0, W, S);
    std::vector<V3> P, N;
    r->lo = {1e9f, 1e9f, 1e9f}, r->hi = {-1e9f, -1e9f, -1e9f};
    for (size_t i = 0; i < r->md.parts.size(); i++) {
        P.resize(r->md.parts[i].pos.size()), N.resize(P.size());
        skinned(r->md.parts[i], r->skins[i], S, P, N);
        for (const V3& v : P) {
            r->lo = {std::min(r->lo.x, v.x), std::min(r->lo.y, v.y), std::min(r->lo.z, v.z)};
            r->hi = {std::max(r->hi.x, v.x), std::max(r->hi.y, v.y), std::max(r->hi.z, v.z)};
        }
    }
    if (r->md.parts.empty() || r->hi.x < r->lo.x) { *why = "its model has nothing to draw"; return nullptr; }
    return r;
}

void draw_item(const Rig& r, int size, Frame& out, float tilt = 0, bool upright = false) {
    std::vector<M4> W, S;
    pose(r, 0, W, S);
    const auto& parts = r.md.parts;
    std::vector<std::vector<V3>> P(parts.size()), N(parts.size());
    const float ct = std::cos(tilt), st = std::sin(tilt);
    auto stand = [&](V3 v) { const V3 u{v.x, v.z, -v.y}; return V3{u.x * ct - u.y * st, u.x * st + u.y * ct, u.z}; };   // model +z to screen up, then turned by tilt
    V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (size_t i = 0; i < parts.size(); i++) {
        P[i].resize(parts[i].pos.size()), N[i].resize(P[i].size());
        skinned(parts[i], r.skins[i], S, P[i], N[i]);
        for (size_t v = 0; v < P[i].size(); v++) {
            if (upright) P[i][v] = stand(P[i][v]), N[i][v] = stand(N[i][v]);
            lo = {std::min(lo.x, P[i][v].x), std::min(lo.y, P[i][v].y), std::min(lo.z, P[i][v].z)};
            hi = {std::max(hi.x, P[i][v].x), std::max(hi.y, P[i][v].y), std::max(hi.z, P[i][v].z)};
        }
    }
    const float dx = hi.x - lo.x, dy = hi.y - lo.y, dz = hi.z - lo.z;
    const float half = 0.5f * std::sqrt(dx * dx + dy * dy + dz * dz);
    const V3 target{(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f + (upright ? half * -0.18f : 0), (lo.z + hi.z) * 0.5f};
    constexpr float kFov = 24;   // degrees
    const float yaw = upright ? 0 : 0.5f, pitch = upright ? 0.12f : 0.45f;   // radians
    const float d = half * (upright ? 1.35f : 1.0f) / std::tan(kFov * 3.14159265f / 360);
    const V3 eye{target.x + std::sin(yaw) * std::cos(pitch) * d, target.y + std::sin(pitch) * d, target.z + std::cos(yaw) * std::cos(pitch) * d};
    const int ss = 2;
    Raster rs;
    rs.begin(size * ss, size * ss, eye, target, kFov);
    std::vector<std::vector<Raster::SV>> sv(parts.size());
    std::vector<V3> all;
    for (size_t i = 0; i < parts.size(); i++) {
        sv[i].resize(P[i].size());
        for (size_t v = 0; v < P[i].size(); v++) sv[i][v] = rs.project(P[i][v], N[i][v], parts[i].uv[v * 2], parts[i].uv[v * 2 + 1]), all.push_back(sv[i][v].p);
    }
    rs.shadow_begin(all);
    for (size_t i = 0; i < parts.size(); i++) {
        if (parts[i].mode == 1) continue;
        const auto& t = parts[i].tri;
        for (size_t k = 0; k + 2 < t.size(); k += 3) rs.shadow_tri(sv[i][t[k]].p, sv[i][t[k + 1]].p, sv[i][t[k + 2]].p);
    }
    for (size_t i = 0; i < parts.size(); i++) rs.part(parts[i], sv[i], 1, 0, rs.H);
    rs.resolve(ss, out);
}

struct Shared {
    std::mutex mu;
    bool started = false, on = false;
    int want = 0, w = 0, h = 0;
    Frame frame;
    int frame_of = -1;
    uint64_t seq = 0;
    Frame portrait[SURVIVORS_CHARACTERS];
    bool bad[SURVIVORS_CHARACTERS] = {};
    Frame item[survivors_models::kItems];
} g;

void models_main(std::string romfs) {
    for (int i = 0; i < 256; i++) lin_lut[i] = std::pow(i / 255.0f, 2.2f);
    for (int i = 0; i < 4096; i++) srgb_lut[i] = (unsigned char)std::clamp(std::pow(i / 4095.0f, 1 / 2.2f) * 255.0f + 0.5f, 0.0f, 255.0f);
    game_font::Reader rd;
    const bool files = rd.open(romfs);
    if (!files) logf("survivors: the character models could not be read at %s", romfs.c_str());
    std::unique_ptr<Rig> rig[SURVIVORS_CHARACTERS];
    bool bad[SURVIVORS_CHARACTERS] = {}, drawn[SURVIVORS_CHARACTERS] = {};
    int current = -1;
    int64_t since = now_ms(), hidden_at = now_ms();
    auto need = [&](int i) {
        if (rig[i] || bad[i]) return;
        std::string why = "the game files could not be read";
        const int64_t t0 = now_ms();
        if (files) rig[i] = load_rig(rd, survivors_characters[i], &why);
        bad[i] = !rig[i];
        if (bad[i]) logf("survivors: %s: %s", survivors_characters[i].name, why.c_str());
        else logf("survivors: %s: model ready in %d ms", survivors_characters[i].name, (int)(now_ms() - t0));
        std::lock_guard<std::mutex> l(g.mu);
        g.bad[i] = bad[i];
    };
    for (int i = 0; i < survivors_models::kItems && files; i++) {
        std::string why;
        const int64_t t0 = now_ms();
        const auto r = load_item(rd, kItemFiles[i], &why);
        if (!r) { logf("survivors: item picture %s: %s", kItemFiles[i], why.c_str()); continue; }
        Frame f;
        draw_item(*r, survivors_models::kItemSize, f, -0.45f, i == survivors_models::kSpinSword);
        if (i == survivors_models::kSpinSword) {
            Arc arc;
            if (load_spin_arc(rd, arc, &why)) draw_arc_under(arc, f), recenter(f);
            else logf("survivors: item picture %s: %s", kItemFiles[i], why.c_str());
        }
        logf("survivors: item picture %s: %zu parts, drawn in %d ms", kItemFiles[i], r->md.parts.size(), (int)(now_ms() - t0));
        std::lock_guard<std::mutex> l(g.mu);
        g.item[i] = std::move(f);
    }
    for (;;) {
        bool on;
        int want, w, h;
        {
            std::lock_guard<std::mutex> l(g.mu);
            on = g.on, want = g.want, w = g.w, h = g.h;
        }
        const int64_t now = now_ms();
        if (!on || w < 16 || h < 16) {
            if (!on && now - hidden_at > 5000)
                for (auto& r : rig) r.reset();
            if (!on) current = -1;
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            continue;
        }
        hidden_at = now;
        need(want);
        if (want != current) current = want, since = now_ms();
        if (rig[want]) {
            const float secs = (now_ms() - since) / 1000.0f;
            const float turn = std::exp(-secs * 5) * 0.9f;
            Frame f;
            draw_rig(*rig[want], secs, 0.28f + 0.10f * std::sin(secs * 0.6f) - turn, false, w, h, f);
            std::lock_guard<std::mutex> l(g.mu);
            g.frame = std::move(f), g.frame_of = want, g.seq++;
        }
        for (int i = 0; i < SURVIVORS_CHARACTERS; i++) {
            if (drawn[i] || bad[i]) continue;
            need(i);
            if (!rig[i]) continue;
            Frame f;
            draw_rig(*rig[i], 0, 0.35f, true, survivors_models::kPortrait, survivors_models::kPortrait, f);
            drawn[i] = true;
            std::lock_guard<std::mutex> l(g.mu);
            g.portrait[i] = std::move(f);
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(std::max<int64_t>(4, 33 - (now_ms() - now))));
    }
}

}  // namespace
}  // namespace mkwvk::survivors_rig

namespace mkwvk::survivors_models {

using survivors_rig::g;

void start(const std::string& romfs) {
    {
        std::lock_guard<std::mutex> l(g.mu);
        if (g.started) return;
        g.started = true;
    }
    std::thread(survivors_rig::models_main, romfs).detach();
}
void show(bool on, int character, int w, int h) {
    std::lock_guard<std::mutex> l(g.mu);
    g.on = on;
    if (on) g.want = std::clamp(character, 0, SURVIVORS_CHARACTERS - 1), g.w = std::min(w * 4 / 5, 1000), g.h = std::min(h * 4 / 5, 1200);
}
bool failed(int character) {
    std::lock_guard<std::mutex> l(g.mu);
    return g.bad[character];
}
bool take(std::vector<unsigned char>& rgba, int* w, int* h, int* character, uint64_t* seq) {
    std::lock_guard<std::mutex> l(g.mu);
    if (g.seq == *seq || g.frame.rgba.empty()) return false;
    rgba = g.frame.rgba, *w = g.frame.w, *h = g.frame.h, *character = g.frame_of, *seq = g.seq;
    return true;
}
bool take_item(int item, std::vector<unsigned char>& rgba) {
    std::lock_guard<std::mutex> l(g.mu);
    if (item < 0 || item >= kItems || g.item[item].rgba.empty()) return false;
    rgba = g.item[item].rgba;
    return true;
}
bool take_portrait(int character, std::vector<unsigned char>& rgba) {
    std::lock_guard<std::mutex> l(g.mu);
    if (g.portrait[character].rgba.empty()) return false;
    rgba = g.portrait[character].rgba;
    return true;
}

}  // namespace mkwvk::survivors_models

// sv_cut_spirv.h alone: no game, GPU or Vulkan. Argument: a folder for the patched modules (for spirv-val)
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <string>
#include <vector>

#include "sv_cut_spirv.h"

namespace {

int failed = 0;
void need(bool ok, const char* what) {
    if (!ok) std::printf("FAIL: %s\n", what), failed++;
}

bool has_op(const std::vector<uint32_t>& w, uint32_t code, uint32_t first = ~0u, uint32_t second = ~0u) {
    for (size_t at = 5; at < w.size() && (w[at] >> 16);) {
        const uint32_t n = w[at] >> 16;
        if ((w[at] & 0xffff) == code && (first == ~0u || (n > 1 && w[at + 1] == first)) && (second == ~0u || (n > 2 && w[at + 2] == second)))
            return true;
        at += n;
    }
    return false;
}

void save(const std::string& dir, const char* name, const std::vector<uint32_t>& w) {
    if (dir.empty()) return;
    FILE* f = std::fopen((dir + "/" + name).c_str(), "wb");
    if (f) std::fwrite(w.data(), 4, w.size(), f), std::fclose(f);
}

std::vector<uint32_t> early_module() {
    using namespace sv_cut_spirv::detail;
    std::vector<uint32_t> w = {kMagic, 0x00010000, 0, 12, 0};
    Out o{w};
    o.op(OpCapability, {kCapShader});
    o.op(OpMemoryModel, {0, 1});
    o.op_string(OpEntryPoint, {kFragment, 3}, "main");
    {
        size_t at = 5;
        while ((w[at] & 0xffff) != OpEntryPoint) at += w[at] >> 16;
        w.push_back(7);
        w[at] += 1u << 16;
    }
    o.op(OpExecutionMode, {3, kOriginUpperLeft});
    o.op(OpExecutionMode, {3, kEarlyTests});
    o.op(OpDecorate, {7, 30, 0});
    o.op(OpTypeVoid, {1});
    o.op(OpTypeFunction, {2, 1});
    o.op(OpTypeFloat, {4, 32});
    o.op(OpTypeVector, {5, 4, 4});
    o.op(OpTypePointer, {6, 3, 5});
    o.op(OpVariable, {6, 7, 3});
    o.op(OpConstant, {4, 8, fbits(1.0f)});
    o.op(OpFunction, {1, 3, 0, 2});
    o.op(OpLabel, {9});
    o.op(OpReturn, {});
    o.op(OpFunctionEnd, {});
    return w;
}

struct V3 {
    double x, y, z;
};
V3 sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 unit(V3 a) {
    const double l = std::sqrt(dot(a, a));
    return {a.x / l, a.y / l, a.z / l};
}
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

struct Scene {
    float cam[0x130 / 4]{};
    float vp[6] = {0, 0, 1920, 1080, 0, 1};
    double m[16];
};

Scene make_scene(V3 eye, V3 at) {
    Scene sc;
    const V3 f = unit(sub(at, eye)), s = unit(cross(f, {0, 1, 0})), u = cross(s, f);
    const double view[16] = {s.x, s.y, s.z, -dot(s, eye), u.x, u.y, u.z, -dot(u, eye), -f.x, -f.y, -f.z, dot(f, eye), 0, 0, 0, 1};
    const double n = 0.5, fa = 500, t = std::tan(0.5 * 60 * 3.14159265358979 / 180), aspect = 1920.0 / 1080;
    const double proj[16] = {1 / (aspect * t), 0, 0, 0, 0, 1 / t, 0, 0, 0, 0, -(fa + n) / (fa - n), -2 * fa * n / (fa - n), 0, 0, -1, 0};
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) {
            double v = 0;
            for (int i = 0; i < 4; i++) v += proj[r * 4 + i] * view[i * 4 + c];
            sc.m[r * 4 + c] = v;
            sc.cam[0x30 / 4 + r * 4 + c] = (float)v;
            sc.cam[0x70 / 4 + r * 4 + c] = (float)proj[r * 4 + c];
        }
    sc.cam[0x120 / 4] = 1920, sc.cam[0x124 / 4] = 1080;
    return sc;
}

double clamp01(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

struct Places {
    static constexpr uint32_t n = 128;
    static constexpr float x0 = -22, z0 = -36, step = 0.5f;
    std::vector<float> buf = std::vector<float>(1 + 2 * n * n, -1e30f);
    Places() {
        for (uint32_t i = 1; i + 1 < n; i++)
            for (uint32_t j = 1; j + 1 < n; j++) {
                const double x = x0 + j * step, z = z0 + i * step;
                float h = 2;
                if (x >= 8 && x <= 12 && z >= -2 && z <= 0) h = -1e30f;
                if (x >= 13) h = -1e30f;
                if (x > 6.5 && x <= 8.5) h = 2.5;
                if (x <= 6.5) h = -3;
                buf[1 + i * n + j] = h;
            }
    }
};

double cut_at(const Scene& sc, const float* b, const std::vector<float>& places, V3 p, V3* back, bool* covers = nullptr) {
    double clip[4];
    for (int r = 0; r < 4; r++) clip[r] = sc.m[r * 4] * p.x + sc.m[r * 4 + 1] * p.y + sc.m[r * 4 + 2] * p.z + sc.m[r * 4 + 3];
    const double nx = clip[0] / clip[3], ny = clip[1] / clip[3], nz = clip[2] / clip[3];
    const double fx = sc.vp[0] + (nx + 1) * sc.vp[2] / 2, fy = sc.vp[1] + (1 - ny) * sc.vp[3] / 2;
    const double fz = sc.vp[4] + (nz + 1) / 2 * (sc.vp[5] - sc.vp[4]);
    double h[4];
    for (int r = 0; r < 4; r++) h[r] = b[r] * fx + b[4 + r] * fy + b[8 + r] * fz + b[12 + r];
    const V3 w{h[0] / h[3], h[1] / h[3], h[2] / h[3]};
    *back = w;
    const V3 rel = sub(w, {b[16], b[17], b[18]}), axis{b[20], b[21], b[22]};
    const double s = dot(rel, axis);
    const V3 off = sub(rel, {axis.x * s, axis.y * s, axis.z * s});
    const double r = std::sqrt(dot(off, off)), s1 = std::fmax(s, 0.01);
    const double lx = w.x - b[38], lz = w.z - b[39];
    bool not_link = lx * lx + lz * lz > sv_cut_spirv::kBodyRadius * sv_cut_spirv::kBodyRadius || w.y > b[27];
    for (uint32_t i = 0; i < sv_cut_spirv::kFoes; i++) {
        const float* e = b + 40 + 4 * i;
        const double ex = w.x - e[0], ez = w.z - e[1];
        not_link = not_link && (ex * ex + ez * ez > sv_cut_spirv::kFoeRadius * sv_cut_spirv::kFoeRadius || w.y < e[2] || w.y > e[3]);
    }
    const bool above = w.y > b[23];
    const bool core = r < b[24] * s1 && s < b[19] - b[25];
    const V3 hv{b[38] - b[16], b[30] + sv_cut_spirv::kHeadUp - b[17], b[39] - b[18]};
    const double hl = std::sqrt(dot(hv, hv)), hs = dot(rel, hv) / hl;
    const V3 hoff = sub(rel, {hv.x * hs / hl, hv.y * hs / hl, hv.z * hs / hl});
    const bool head = std::sqrt(dot(hoff, hoff)) < sv_cut_spirv::kHeadRadius / hl * std::fmax(hs, 0.01) && hs < hl - sv_cut_spirv::kHeadMargin;
    if (covers) *covers = head && above && not_link;
    if (!(std::fabs(b[26]) > 0) || !not_link || !above) return 0;
    const double circle_f = clamp01((b[28] - r / s1) * b[29]), feet = b[30], tol = b[31];
    const double reach = (feet - b[17]) / std::fmin(rel.y, -1e-4);
    const double qx = b[16] + rel.x * reach, qz = b[18] + rel.z * reach;
    const double u = std::clamp((qx - b[32]) * b[34], 0.0, (double)b[35]), v = std::clamp((qz - b[33]) * b[34], 0.0, (double)b[35]);
    const double i0 = std::floor(u), j0 = std::floor(v), i1 = std::fmin(i0 + 1, b[35]), j1 = std::fmin(j0 + 1, b[35]);
    const auto at = [&](double j, double i) {
        const double d = places[(size_t)(b[37] + j * b[36] + i)] - feet;
        return d < sv_cut_spirv::kWalkUp && d + tol > 0 ? 1.0 : 0.0;
    };
    const double fu = u - i0, fv = v - j0;
    const double top = at(j0, i0) + (at(j0, i1) - at(j0, i0)) * fu, bottom = at(j1, i0) + (at(j1, i1) - at(j1, i0)) * fu;
    const double pu = std::floor(std::clamp((w.x - b[32]) * b[34], 0.0, (double)b[35]) + 0.5);
    const double pv = std::floor(std::clamp((w.z - b[33]) * b[34], 0.0, (double)b[35]) + 0.5);
    const bool ground = std::fabs(w.y - places[(size_t)(b[37] + pv * b[36] + pu)]) < sv_cut_spirv::kGround;
    return (core ? 1 : ground ? 0 : circle_f * std::clamp((top + (bottom - top) * fv - 0.5) * sv_cut_spirv::kWalkSharp + 0.5, 0.0, 1.0)) * std::fabs(b[26]);
}

V3 off_axis(const float* b, double s, double up) {
    const V3 axis{b[20], b[21], b[22]}, side = unit(cross(axis, {1, 0, 0}));
    return {b[16] + axis.x * s + side.x * up, b[17] + axis.y * s + side.y * up, b[18] + axis.z * s + side.z * up};
}

V3 along(V3 a, V3 b, double k) { return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k}; }

}   // namespace

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "";
    std::vector<uint32_t> out;
    const char* why = "";

    const std::vector<uint32_t> bare = sv_cut_spirv::bare_fragment();
    need(sv_cut_spirv::patch(bare, out, &why), "the bare module is patched");
    need(has_op(out, sv_cut_spirv::detail::OpDemoteToHelperInvocation), "the bare module demotes");
    need(has_op(out, sv_cut_spirv::detail::OpCapability, sv_cut_spirv::detail::kCapDemote), "the bare module has the demote capability");
    need(has_op(out, sv_cut_spirv::detail::OpStore), "the bare module writes its mark");
    need(has_op(out, sv_cut_spirv::detail::OpTypePointer, ~0u, sv_cut_spirv::detail::kStorageBuffer), "the marks are a storage buffer");
    save(dir, "bare_cut.spv", out);

    const std::vector<uint32_t> early = early_module();
    need(has_op(early, sv_cut_spirv::detail::OpExecutionMode, 3, sv_cut_spirv::detail::kEarlyTests), "the test module has early tests");
    need(sv_cut_spirv::patch(early, out, &why), "the early module is patched");
    need(!has_op(out, sv_cut_spirv::detail::OpExecutionMode, 3, sv_cut_spirv::detail::kEarlyTests), "the early tests are taken off");
    need(has_op(out, sv_cut_spirv::detail::OpExtension), "SPIR-V 1.0 gets the demote extension");
    int extensions = 0;
    for (size_t at = 5; at < out.size() && (out[at] >> 16); at += out[at] >> 16) extensions += (out[at] & 0xffff) == sv_cut_spirv::detail::OpExtension;
    need(extensions == 2, "SPIR-V 1.0 gets the storage buffer extension too");
    need(has_op(out, sv_cut_spirv::detail::OpDecorate, ~0u, sv_cut_spirv::detail::kDescriptorSet), "the block has a set");
    save(dir, "early_cut.spv", out);

    std::vector<uint32_t> newer = early_module();
    newer[1] = sv_cut_spirv::detail::kSpirv16;
    need(sv_cut_spirv::patch(newer, out, &why), "a SPIR-V 1.6 module is patched");
    need(!has_op(out, sv_cut_spirv::detail::OpExtension), "SPIR-V 1.6 needs no extension");
    save(dir, "newer_cut_v16.spv", out);

    std::vector<uint32_t> not_fragment = bare;
    for (size_t at = 5; at < not_fragment.size(); at += not_fragment[at] >> 16)
        if ((not_fragment[at] & 0xffff) == sv_cut_spirv::detail::OpEntryPoint) not_fragment[at + 1] = 0;
    need(!sv_cut_spirv::patch(not_fragment, out, &why), "a vertex module is refused");

    need(has_op(out, sv_cut_spirv::detail::OpConvertFToU), "the cut reads the places");

    const Places pl;
    const V3 link{10, 2, -4}, eye{10, 18.24, 8.18};
    const Scene sc = make_scene(eye, {link.x, link.y + sv_cut_spirv::kFocusUp, link.z});
    const float feet[3] = {(float)link.x, (float)link.y, (float)link.z};
    constexpr uint32_t kF = sv_cut_spirv::kVec4s * 4;
    float b[kF];
    need(sv_cut_spirv::fill_block(sc.cam, sc.vp, 1920, 1080, feet, 0.5f, 4.5f, 1.2f, b), "the block is filled");
    need(std::fabs(b[16] - eye.x) < 1e-3 && std::fabs(b[17] - eye.y) < 1e-3 && std::fabs(b[18] - eye.z) < 1e-3, "the eye is found");
    float bare_b[kF];
    std::copy(b, b + kF, bare_b);
    sv_cut_spirv::set_places(b, Places::x0, Places::z0, Places::step, Places::n, 1);

    const V3 mid{link.x, link.y + sv_cut_spirv::kFocusUp, link.z};
    const V3 rock = along(eye, mid, 0.6);
    V3 back{};
    bool covers = false;
    need(cut_at(sc, b, pl.buf, rock, &back, &covers) > 0.99, "the rock between the camera and Link is cut");
    need(covers, "the rock between the camera and Link marks its draw");
    {
        float fb[kF];
        std::memcpy(fb, b, sizeof fb);
        const float foe[1][4] = {{(float)rock.x, (float)rock.z, (float)rock.y - 1, (float)rock.y + 1}};
        sv_cut_spirv::set_foes(fb, foe, 1);
        V3 spare{};
        need(cut_at(sc, fb, pl.buf, rock, &spare) < 1e-6, "an enemy where the rock is is not cut");
    }
    const V3 head_pt{link.x, link.y + sv_cut_spirv::kHeadUp, link.z}, step_pt{link.x, link.y + 0.6, link.z + 0.6};
    V3 spare{};
    cut_at(sc, b, pl.buf, along(eye, head_pt, 0.9), &spare, &covers);
    need(covers, "a roof over Link's head marks its draw");
    cut_at(sc, b, pl.buf, step_pt, &spare, &covers);
    need(!covers, "a low step in front of Link's legs marks nothing");
    need(std::fabs(back.x - rock.x) < 1e-2 && std::fabs(back.y - rock.y) < 1e-2 && std::fabs(back.z - rock.z) < 1e-2,
         "the fragment's world point is found again");
    cut_at(sc, b, pl.buf, mid, &back, &covers);
    need(!covers, "Link's middle marks nothing");
    const V3 floor_hit = along(eye, mid, (14.0 - 2) / (14 - mid.y));
    need(cut_at(sc, b, pl.buf, floor_hit, &back) < 1e-6, "the floor behind Link is not cut");
    need(cut_at(sc, b, pl.buf, along(eye, floor_hit, 0.97), &back) < 1e-6, "a point 0.36 m over the floor is not cut");
    need(cut_at(sc, b, pl.buf, along(eye, floor_hit, 0.7), &back) > 0.99, "a point 3.6 m over the floor on Link's line is cut");
    const V3 beside{rock.x + 1.2, rock.y, rock.z};
    need(cut_at(sc, b, pl.buf, beside, &back, &covers) > 0.99 && !covers, "the rock beside Link's line, with floor at his level behind it, is cut and does not mark its draw");
    need(cut_at(sc, b, pl.buf, {13, 5, -2}, &back, &covers) < 1e-6 && !covers, "a rock in the circle in front of a drop is not cut");
    need(cut_at(sc, b, pl.buf, {7, 5, -2}, &back, &covers) < 1e-6 && !covers, "a rock in the circle in front of a floor 5 m below Link is not cut");
    need(cut_at(sc, b, pl.buf, {link.x, link.y, link.z - 6}, &back) < 1e-6, "the floor behind Link is not cut");
    need(cut_at(sc, b, pl.buf, {8, 2.7, -4}, &back, &covers) < 1e-6 && !covers, "the ground of a terrace 0.5 m above Link, in the circle, is not cut");
    need(cut_at(sc, b, pl.buf, {8, 3.6, -4}, &back) > 0.99, "a stone on that terrace, with it behind, is cut");
    need(cut_at(sc, b, pl.buf, {link.x + 3, link.y, link.z + 3}, &back) < 1e-6, "the floor in front of Link is not cut");
    need(cut_at(sc, b, pl.buf, {link.x + 1.5, link.y + 1, link.z + 1}, &back) > 0.99, "a post in front of Link, with floor behind it, is cut");
    need(cut_at(sc, b, pl.buf, {link.x, link.y + 1, link.z - 2}, &back) > 0.99, "a post behind Link, with floor behind it, is cut");
    need(cut_at(sc, b, pl.buf, {link.x, link.y + 1, link.z + 3}, &back) < 1e-6, "a post with the rock's place behind it is not cut");
    need(cut_at(sc, b, pl.buf, {link.x, link.y + 3.5, link.z - 6}, &back, &covers) < 1e-6 && !covers,
         "a point outside the circle is not cut and marks nothing");
    const double len = b[19], half = len * 0.6 * (b[28] - 0.5 / b[29]);
    const double edge_cut = cut_at(sc, b, pl.buf, off_axis(b, len * 0.6, -half), &back);
    need(edge_cut > 0.3 && edge_cut < 0.7, "the circle's soft edge cuts part");
    for (double up = 0.1; up < 2.15; up += 0.1)
        for (int k = 0; k < 8; k++) {
            const V3 own{link.x + 0.3 * std::cos(k * 0.785398), link.y + up, link.z + 0.3 * std::sin(k * 0.785398)};
            if (cut_at(sc, b, pl.buf, own, &back, &covers) > 0 || covers) {
                need(false, "Link's own body is never cut and marks nothing");
                up = 9;
                break;
            }
        }
    float off[kF];
    std::copy(b, b + kF, off);
    off[26] = 0;
    need(cut_at(sc, off, pl.buf, rock, &back) < 1e-6, "a draw that is not on is not cut");
    off[26] = 0.5f;
    need(std::fabs(cut_at(sc, off, pl.buf, rock, &back) - 0.5) < 1e-6, "a draw fading out is cut by its on value");
    std::vector<float> second(pl.buf.size(), -1e30f);
    std::copy(pl.buf.begin() + 1, pl.buf.begin() + 1 + Places::n * Places::n, second.begin() + 1 + Places::n * Places::n);
    float b2[kF];
    std::copy(b, b + kF, b2);
    sv_cut_spirv::set_places(b2, Places::x0, Places::z0, Places::step, Places::n, 1 + Places::n * Places::n);
    need(cut_at(sc, b2, second, beside, &back) > 0.99, "a block reads its own slot of places");
    need(cut_at(sc, b, second, beside, &back) < 1e-6, "an empty slot cuts nothing outside the core");
    need(cut_at(sc, bare_b, pl.buf, rock, &back) > 0.99, "with no places the core is still cut");
    need(cut_at(sc, bare_b, pl.buf, beside, &back) < 1e-6, "with no places nothing else is cut");

    float wrong[0x130 / 4];
    std::copy(std::begin(sc.cam), std::end(sc.cam), std::begin(wrong));
    wrong[0xa8 / 4] = 0, wrong[0xac / 4] = 1;
    need(!sv_cut_spirv::fill_block(wrong, sc.vp, 1920, 1080, feet, 0.5f, 4.5f, 1.2f, b), "an orthographic camera is refused");
    need(!sv_cut_spirv::fill_block(sc.cam, sc.vp, 1280, 720, feet, 0.5f, 4.5f, 1.2f, b), "another target's camera is refused");
    const Scene low = make_scene({0, 1.5, 3}, {link.x, link.y + sv_cut_spirv::kFocusUp, link.z + 90});
    const float far_up[3] = {(float)link.x, (float)link.y + 90, (float)link.z + 90};
    need(!sv_cut_spirv::fill_block(low.cam, low.vp, 1920, 1080, far_up, 0.5f, 4.5f, 1.2f, b), "a camera below Link is refused");

    if (failed) return std::printf("%d checks failed\n", failed), 1;
    std::puts("all checks passed");
    return 0;
}

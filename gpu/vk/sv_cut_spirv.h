// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

namespace sv_cut_spirv {

constexpr uint32_t kSet = 1;
constexpr uint32_t kFoes = 16, kVec4s = 10 + kFoes, kWords = 4;
constexpr uint32_t kBytes = kVec4s * 16 + kWords * 4;
constexpr float kFocusUp = 0.8f, kMarkRadius = 0.7f, kMarkMargin = 0.6f, kBodyRadius = 0.35f, kBodyTop = 2.2f;   // metres
constexpr float kHeadUp = 1.2f, kHeadRadius = 0.25f, kHeadMargin = 0.3f;   // metres: a draw is cut only if it has a pixel this near the line from the eye to Link's head, before it
constexpr uint32_t kStackShift = 2u << 16, kMaskBase = 4u << 16, kMaskSide = 256, kMaskCell = 16, kMaskRecent = 3;   // binding 1: head marks, stacked marks, then a screen mask of cells of kMaskCell pixels holding the frame stamp a head-marked draw was cut there
constexpr float kRefLen = 19.4f, kLeastScale = 0.4f;   // metres from the eye to Link at which the circle has its set radius; nearer, it shrinks, to this part at least
constexpr float kFoeRadius = 1.0f;   // metres round an enemy never cut
constexpr float kWalkSharp = 4.0f;   // the walk blend's slope at its middle: the soft band at a path's edge is 1/kWalkSharp of a sample
constexpr float kWalkTol = 2.0f, kWalkUp = 1.0f, kGround = 0.4f;   // metres a walk floor may be below and above Link's feet to count as his level; a pixel this near the walk floor under it is ground
// vec4 0..3 fragment to world, 4 eye and L, 5 axis and floor y, 6 core radius/L, core margin, on (below 0: only stacked on a cut draw), Link's body top y, 7 circle radius/L, L/edge, feet y, walk tolerance, 8 places x0, z0, 1/step, n-1, 9 places n, first, Link x, z, 10.. an enemy's x, z, bottom y, top y; words: binding 1's stamp index, tag index, stamp, tag

namespace detail {
enum : uint32_t {
    OpNop = 0, OpSourceContinued = 2, OpSource = 3, OpSourceExtension = 4, OpName = 5, OpMemberName = 6, OpString = 7, OpLine = 8,
    OpExtension = 10, OpExtInstImport = 11, OpExtInst = 12, OpMemoryModel = 14, OpEntryPoint = 15, OpExecutionMode = 16,
    OpCapability = 17, OpTypeVoid = 19, OpTypeBool = 20, OpTypeInt = 21, OpTypeFloat = 22, OpTypeVector = 23, OpTypeRuntimeArray = 29, OpTypeStruct = 30,
    OpTypePointer = 32, OpTypeFunction = 33, OpConstant = 43, OpConvertFToU = 109, OpFunction = 54, OpFunctionParameter = 55, OpFunctionEnd = 56,
    OpVariable = 59, OpLoad = 61, OpStore = 62, OpAccessChain = 65, OpDecorate = 71, OpMemberDecorate = 72, OpDecorationGroup = 73,
    OpGroupDecorate = 74, OpGroupMemberDecorate = 75, OpCompositeExtract = 81, OpIAdd = 128, OpISub = 130, OpINotEqual = 171, OpULessThanEqual = 178, OpFAdd = 129, OpFSub = 131, OpFMul = 133,
    OpFDiv = 136, OpVectorTimesScalar = 142, OpLogicalOr = 166, OpLogicalAnd = 167, OpSelect = 169, OpFOrdLessThan = 184, OpFOrdGreaterThan = 186, OpSelectionMerge = 247, OpLabel = 248, OpBranch = 249,
    OpBranchConditional = 250, OpReturn = 253, OpNoLine = 317, OpModuleProcessed = 330, OpExecutionModeId = 331,
    OpDecorateId = 332, OpDemoteToHelperInvocation = 5380, OpDecorateString = 5632, OpMemberDecorateString = 5633,
};
constexpr uint32_t kMagic = 0x07230203, kCapShader = 1, kCapDemote = 5379, kFragment = 4, kOriginUpperLeft = 7, kEarlyTests = 9,
                   kBlock = 2, kArrayStride = 6, kBuiltIn = 11, kOffset = 35, kDescriptorSet = 34, kBinding = 33, kFragCoord = 15,
                   kInput = 1, kUniform = 2, kStorageBuffer = 12, kFAbs = 4, kFloor = 8, kFract = 10, kSqrt = 31, kFMin = 37, kFMax = 40,
                   kFClamp = 43, kFMix = 46, kNClamp = 81,
                   kSpirv13 = 0x00010300, kSpirv14 = 0x00010400, kSpirv16 = 0x00010600;
constexpr const char* kDemoteExt = "SPV_EXT_demote_to_helper_invocation";
constexpr const char* kStorageExt = "SPV_KHR_storage_buffer_storage_class";
constexpr const char* kGlsl = "GLSL.std.450";

inline void put_string(std::vector<uint32_t>& w, const char* s) {
    const size_t n = std::strlen(s) + 1, at = w.size();
    w.resize(at + (n + 3) / 4, 0);
    std::memcpy(&w[at], s, n);
}
inline bool string_is(const uint32_t* a, size_t words_left, const char* s) {
    const size_t n = std::strlen(s) + 1;
    return words_left * 4 >= n && !std::memcmp(a, s, n);
}
inline bool preamble(uint32_t code) {
    switch (code) {
    case OpNop: case OpSourceContinued: case OpSource: case OpSourceExtension: case OpName: case OpMemberName: case OpString:
    case OpLine: case OpNoLine: case OpExtension: case OpExtInstImport: case OpMemoryModel: case OpEntryPoint: case OpExecutionMode:
    case OpExecutionModeId: case OpCapability: case OpModuleProcessed: case OpDecorate: case OpMemberDecorate: case OpDecorationGroup:
    case OpGroupDecorate: case OpGroupMemberDecorate: case OpDecorateId: case OpDecorateString: case OpMemberDecorateString:
        return true;
    default: return false;
    }
}
inline uint32_t fbits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

struct Out {
    std::vector<uint32_t>& w;
    void op(uint32_t code, std::initializer_list<uint32_t> operands) {
        w.push_back((uint32_t)(operands.size() + 1) << 16 | code);
        w.insert(w.end(), operands);
    }
    void op_string(uint32_t code, std::initializer_list<uint32_t> before, const char* s) {
        const size_t at = w.size();
        w.push_back(0);
        w.insert(w.end(), before);
        put_string(w, s);
        w[at] = (uint32_t)(w.size() - at) << 16 | code;
    }
};
}   // namespace detail

inline std::vector<uint32_t> bare_fragment() {
    using namespace detail;
    std::vector<uint32_t> w = {kMagic, 0x00010300, 0, 5, 0};
    Out o{w};
    o.op(OpCapability, {kCapShader});
    o.op(OpMemoryModel, {0, 1});
    o.op_string(OpEntryPoint, {kFragment, 3}, "main");
    o.op(OpExecutionMode, {3, kOriginUpperLeft});
    o.op(OpTypeVoid, {1});
    o.op(OpTypeFunction, {2, 1});
    o.op(OpFunction, {1, 3, 0, 2});
    o.op(OpLabel, {4});
    o.op(OpReturn, {});
    o.op(OpFunctionEnd, {});
    return w;
}

inline bool patch(const std::vector<uint32_t>& in, std::vector<uint32_t>& out, const char** why = nullptr) {
    using namespace detail;
    const char* dummy;
    const char*& reason = why ? *why : dummy;
    const size_t n = in.size();
    if (n < 6 || in[0] != kMagic) return reason = "not SPIR-V", false;
    const uint32_t version = in[1];
    uint32_t bound = in[3];

    uint32_t glsl = 0, f32 = 0, v4 = 0, boolean = 0, idx = 0, u32 = 0, ptr_in_v4 = 0, ptr_u_v4 = 0, frag_coord = 0, entry_fn = 0,
             entry_l0 = 0;
    bool has_demote = false, has_ext = false, has_storage_ext = false;
    size_t entry_at = 0, last_capability_end = 0, ext_at = 0, memory_model_at = 0, types_at = 0, first_function = 0, entry_label_at = 0;
    std::map<uint64_t, uint32_t> constants;   // type << 32 | value
    bool in_entry_fn = false;

    for (size_t at = 5; at < n;) {
        const uint32_t count = in[at] >> 16, code = in[at] & 0xffff;
        if (!count || at + count > n) return reason = "a broken instruction", false;
        const uint32_t* a = &in[at];
        if (!types_at && !preamble(code)) types_at = at;
        if (!ext_at && code != OpCapability && code != OpExtension) ext_at = at;
        switch (code) {
        case OpCapability:
            if (count >= 2 && a[1] == kCapDemote) has_demote = true;
            last_capability_end = at + count;
            break;
        case OpExtension:
            if (string_is(a + 1, count - 1, kDemoteExt)) has_ext = true;
            if (string_is(a + 1, count - 1, kStorageExt)) has_storage_ext = true;
            break;
        case OpExtInstImport:
            if (count >= 3 && string_is(a + 2, count - 2, kGlsl)) glsl = a[1];
            break;
        case OpMemoryModel: memory_model_at = at; break;
        case OpEntryPoint:
            if (entry_at) return reason = "more than one entry point", false;
            if (count < 4 || a[1] != kFragment) return reason = "not a fragment module", false;
            entry_at = at, entry_fn = a[2];
            break;
        case OpDecorate:
            if (count == 4 && a[2] == kBuiltIn && a[3] == kFragCoord) frag_coord = a[1];
            break;
        case OpTypeFloat:
            if (count == 3 && a[2] == 32) f32 = a[1];
            break;
        case OpTypeVector:
            if (f32 && a[2] == f32 && a[3] == 4) v4 = a[1];
            break;
        case OpTypeBool: boolean = a[1]; break;
        case OpTypeInt:
            if (a[2] == 32 && (!idx || a[3] == 0)) idx = a[1];
            if (a[2] == 32 && a[3] == 0) u32 = a[1];
            break;
        case OpTypePointer:
            if (v4 && a[3] == v4 && a[2] == kInput) ptr_in_v4 = a[1];
            if (v4 && a[3] == v4 && a[2] == kUniform) ptr_u_v4 = a[1];
            break;
        case OpConstant:
            if (count == 4 && !first_function) constants[(uint64_t)a[1] << 32 | a[3]] = a[2];
            break;
        case OpFunction:
            if (!first_function) first_function = at;
            in_entry_fn = a[2] == entry_fn;
            break;
        case OpLabel:
            if (in_entry_fn && !entry_label_at) entry_label_at = at, entry_l0 = a[1];
            in_entry_fn = false;
            break;
        }
        at += count;
    }
    if (!entry_at) return reason = "not a fragment module", false;
    if (!entry_label_at || !first_function || !types_at || !memory_model_at || !last_capability_end || !ext_at)
        return reason = "no entry block", false;
    if (frag_coord && !ptr_in_v4) return reason = "gl_FragCoord is not a vec4 of 32-bit floats", false;

    std::vector<uint32_t> types;
    Out ty{types};
    if (!f32) ty.op(OpTypeFloat, {f32 = bound++, 32});
    if (!v4) ty.op(OpTypeVector, {v4 = bound++, f32, 4});
    if (!boolean) ty.op(OpTypeBool, {boolean = bound++});
    if (!u32) ty.op(OpTypeInt, {u32 = bound++, 32, 0});
    if (!idx) idx = u32;
    if (!frag_coord && !ptr_in_v4) ty.op(OpTypePointer, {ptr_in_v4 = bound++, kInput, v4});
    if (!ptr_u_v4) ty.op(OpTypePointer, {ptr_u_v4 = bound++, kUniform, v4});
    const uint32_t block = bound++, ptr_block = bound++, ubo = bound++, ptr_u_u32 = bound++;
    std::vector<uint32_t> fields = {block};
    fields.insert(fields.end(), kVec4s, v4);
    fields.insert(fields.end(), kWords, u32);
    types.push_back((uint32_t)(fields.size() + 1) << 16 | OpTypeStruct);
    types.insert(types.end(), fields.begin(), fields.end());
    ty.op(OpTypePointer, {ptr_block, kUniform, block});
    ty.op(OpTypePointer, {ptr_u_u32, kUniform, u32});
    const uint32_t list = bound++, marks_block = bound++, ptr_marks = bound++, marks = bound++, ptr_mark = bound++;
    ty.op(OpTypeRuntimeArray, {list, u32});
    ty.op(OpTypeStruct, {marks_block, list});
    ty.op(OpTypePointer, {ptr_marks, kStorageBuffer, marks_block});
    ty.op(OpTypePointer, {ptr_mark, kStorageBuffer, u32});
    const uint32_t flist = bound++, grid_block = bound++, ptr_grid = bound++, grid = bound++, ptr_far = bound++;
    ty.op(OpTypeRuntimeArray, {flist, f32});
    ty.op(OpTypeStruct, {grid_block, flist});
    ty.op(OpTypePointer, {ptr_grid, kStorageBuffer, grid_block});
    ty.op(OpTypePointer, {ptr_far, kStorageBuffer, f32});
    const auto constant = [&](uint32_t type, uint32_t value) {
        uint32_t& id = constants[(uint64_t)type << 32 | value];
        if (!id) ty.op(OpConstant, {type, id = bound++, value});
        return id;
    };
    uint32_t member[kVec4s + kWords];
    for (uint32_t i = 0; i < kVec4s + kWords; i++) member[i] = constant(idx, i);
    const uint32_t f_zero = constant(f32, fbits(0.0f)), f_one = constant(f32, fbits(1.0f)), f_least = constant(f32, fbits(0.01f)),
                   f_nx = constant(f32, fbits(0.06711056f)), f_ny = constant(f32, fbits(0.00583715f)),
                   f_nz = constant(f32, fbits(52.9829189f)), f_body = constant(f32, fbits(kBodyRadius * kBodyRadius)),
                   f_down = constant(f32, fbits(-1e-4f)), f_up = constant(f32, fbits(kWalkUp)),
                   f_ground = constant(f32, fbits(kGround)), f_half = constant(f32, fbits(0.5f)), f_sharp = constant(f32, fbits(kWalkSharp)),
                   f_head_up = constant(f32, fbits(kHeadUp)), f_head_r = constant(f32, fbits(kHeadRadius)), f_head_m = constant(f32, fbits(kHeadMargin)), f_foe = constant(f32, fbits(kFoeRadius * kFoeRadius)),
                   f_cell = constant(f32, fbits(1.0f / kMaskCell)), f_cell_max = constant(f32, fbits(kMaskSide - 1.0f)),
                   f_cells = constant(f32, fbits((float)kMaskSide)), f_mask_base = constant(f32, fbits((float)kMaskBase)),
                   u_zero = constant(u32, 0), u_recent = constant(u32, kMaskRecent), u_stack = constant(u32, kStackShift);
    ty.op(OpVariable, {ptr_block, ubo, kUniform});
    ty.op(OpVariable, {ptr_marks, marks, kStorageBuffer});
    ty.op(OpVariable, {ptr_grid, grid, kStorageBuffer});
    const bool new_frag_coord = !frag_coord;
    if (new_frag_coord) ty.op(OpVariable, {ptr_in_v4, frag_coord = bound++, kInput});

    std::vector<uint32_t> decorations;
    Out de{decorations};
    de.op(OpDecorate, {block, kBlock});
    for (uint32_t i = 0; i < kVec4s; i++) de.op(OpMemberDecorate, {block, i, kOffset, 16 * i});
    for (uint32_t i = 0; i < kWords; i++) de.op(OpMemberDecorate, {block, kVec4s + i, kOffset, 16 * kVec4s + 4 * i});
    de.op(OpDecorate, {ubo, kDescriptorSet, kSet});
    de.op(OpDecorate, {ubo, kBinding, 0});
    de.op(OpDecorate, {list, kArrayStride, 4});
    de.op(OpDecorate, {marks_block, kBlock});
    de.op(OpMemberDecorate, {marks_block, 0, kOffset, 0});
    de.op(OpDecorate, {marks, kDescriptorSet, kSet});
    de.op(OpDecorate, {marks, kBinding, 1});
    de.op(OpDecorate, {flist, kArrayStride, 4});
    de.op(OpDecorate, {grid_block, kBlock});
    de.op(OpMemberDecorate, {grid_block, 0, kOffset, 0});
    de.op(OpDecorate, {grid, kDescriptorSet, kSet});
    de.op(OpDecorate, {grid, kBinding, 2});
    if (new_frag_coord) de.op(OpDecorate, {frag_coord, kBuiltIn, kFragCoord});

    std::vector<uint32_t> test;
    Out t{test};
    const auto x = [&](uint32_t inst, std::initializer_list<uint32_t> args) {
        const uint32_t r = bound++;
        std::vector<uint32_t> ops = {f32, r, glsl ? glsl : 0, inst};
        ops.insert(ops.end(), args);
        test.push_back((uint32_t)(ops.size() + 1) << 16 | OpExtInst);
        test.insert(test.end(), ops.begin(), ops.end());
        return r;
    };
    const bool new_glsl = !glsl;
    if (new_glsl) glsl = bound++;
    const auto f2 = [&](uint32_t code, uint32_t l, uint32_t r) {
        const uint32_t id = bound++;
        t.op(code, {f32, id, l, r});
        return id;
    };
    const auto part = [&](uint32_t vec, uint32_t i) {
        const uint32_t id = bound++;
        t.op(OpCompositeExtract, {f32, id, vec, i});
        return id;
    };
    const uint32_t fc = bound++;
    t.op(OpLoad, {v4, fc, frag_coord});
    const uint32_t fx = part(fc, 0), fy = part(fc, 1), fz = part(fc, 2);
    uint32_t c[kVec4s];
    for (uint32_t i = 0; i < kVec4s; i++) {
        const uint32_t p = bound++;
        t.op(OpAccessChain, {ptr_u_v4, p, ubo, member[i]});
        t.op(OpLoad, {v4, c[i] = bound++, p});
    }
    const uint32_t h0 = bound++, h1 = bound++, h2 = bound++, s01 = bound++, s012 = bound++, h = bound++;
    t.op(OpVectorTimesScalar, {v4, h0, c[0], fx});
    t.op(OpVectorTimesScalar, {v4, h1, c[1], fy});
    t.op(OpVectorTimesScalar, {v4, h2, c[2], fz});
    t.op(OpFAdd, {v4, s01, h0, h1});
    t.op(OpFAdd, {v4, s012, s01, h2});
    t.op(OpFAdd, {v4, h, s012, c[3]});
    const uint32_t hw = part(h, 3);
    const uint32_t wx = f2(OpFDiv, part(h, 0), hw), wy = f2(OpFDiv, part(h, 1), hw), wz = f2(OpFDiv, part(h, 2), hw);
    const uint32_t rx = f2(OpFSub, wx, part(c[4], 0)), ry = f2(OpFSub, wy, part(c[4], 1)), rz = f2(OpFSub, wz, part(c[4], 2));
    const uint32_t len = part(c[4], 3);
    const uint32_t ax = part(c[5], 0), ay = part(c[5], 1), az = part(c[5], 2), floor_y = part(c[5], 3);
    const uint32_t mark_k = part(c[6], 0), mark_margin = part(c[6], 1), on = part(c[6], 2);
    const uint32_t s = f2(OpFAdd, f2(OpFAdd, f2(OpFMul, rx, ax), f2(OpFMul, ry, ay)), f2(OpFMul, rz, az));
    const uint32_t px = f2(OpFSub, rx, f2(OpFMul, ax, s)), py = f2(OpFSub, ry, f2(OpFMul, ay, s)), pz = f2(OpFSub, rz, f2(OpFMul, az, s));
    const uint32_t r = x(kSqrt, {f2(OpFAdd, f2(OpFAdd, f2(OpFMul, px, px), f2(OpFMul, py, py)), f2(OpFMul, pz, pz))});
    const uint32_t s1 = x(kFMax, {s, f_least});
    const auto test_of = [&](uint32_t code, uint32_t l, uint32_t r) {
        const uint32_t id = bound++;
        t.op(code, {boolean, id, l, r});
        return id;
    };
    const uint32_t bx = f2(OpFSub, wx, part(c[9], 2)), bz = f2(OpFSub, wz, part(c[9], 3));
    uint32_t not_link = test_of(OpLogicalOr, test_of(OpFOrdGreaterThan, f2(OpFAdd, f2(OpFMul, bx, bx), f2(OpFMul, bz, bz)), f_body),
                                test_of(OpFOrdGreaterThan, wy, part(c[6], 3)));
    for (uint32_t i = 10; i < kVec4s; i++) {
        const uint32_t ex = f2(OpFSub, wx, part(c[i], 0)), ez = f2(OpFSub, wz, part(c[i], 1));
        const uint32_t away = test_of(OpLogicalOr, test_of(OpFOrdGreaterThan, f2(OpFAdd, f2(OpFMul, ex, ex), f2(OpFMul, ez, ez)), f_foe),
                                      test_of(OpLogicalOr, test_of(OpFOrdLessThan, wy, part(c[i], 2)), test_of(OpFOrdGreaterThan, wy, part(c[i], 3))));
        not_link = test_of(OpLogicalAnd, not_link, away);
    }
    const uint32_t above = test_of(OpFOrdGreaterThan, wy, floor_y), circle_k = part(c[7], 0);
    const uint32_t core = test_of(OpLogicalAnd, test_of(OpFOrdLessThan, r, f2(OpFMul, mark_k, s1)),
                                  test_of(OpFOrdLessThan, s, f2(OpFSub, len, mark_margin)));
    const uint32_t hx = f2(OpFSub, part(c[9], 2), part(c[4], 0)), hy = f2(OpFSub, f2(OpFAdd, part(c[7], 2), f_head_up), part(c[4], 1)),
                   hz = f2(OpFSub, part(c[9], 3), part(c[4], 2));
    const uint32_t hl = x(kSqrt, {f2(OpFAdd, f2(OpFAdd, f2(OpFMul, hx, hx), f2(OpFMul, hy, hy)), f2(OpFMul, hz, hz))});
    const uint32_t hs = f2(OpFDiv, f2(OpFAdd, f2(OpFAdd, f2(OpFMul, rx, hx), f2(OpFMul, ry, hy)), f2(OpFMul, rz, hz)), hl);
    const uint32_t hk = f2(OpFDiv, hs, hl);
    const uint32_t qx2 = f2(OpFSub, rx, f2(OpFMul, hx, hk)), qy2 = f2(OpFSub, ry, f2(OpFMul, hy, hk)), qz2 = f2(OpFSub, rz, f2(OpFMul, hz, hk));
    const uint32_t hr = x(kSqrt, {f2(OpFAdd, f2(OpFAdd, f2(OpFMul, qx2, qx2), f2(OpFMul, qy2, qy2)), f2(OpFMul, qz2, qz2))});
    const uint32_t head = test_of(OpLogicalAnd, test_of(OpFOrdLessThan, hr, f2(OpFMul, f2(OpFDiv, f_head_r, hl), x(kFMax, {hs, f_least}))),
                                  test_of(OpFOrdLessThan, hs, f2(OpFSub, hl, f_head_m)));
    const uint32_t covers = test_of(OpLogicalAnd, test_of(OpLogicalAnd, head, above), not_link);
    uint32_t word[kWords];
    for (uint32_t i = 0; i < kWords; i++) {
        const uint32_t p = bound++;
        t.op(OpAccessChain, {ptr_u_u32, p, ubo, member[kVec4s + i]});
        t.op(OpLoad, {u32, word[i] = bound++, p});
    }
    const uint32_t circle_f = x(kNClamp, {f2(OpFMul, f2(OpFSub, circle_k, f2(OpFDiv, r, s1)), part(c[7], 1)), f_zero, f_one});
    const uint32_t feet = part(c[7], 2), tol = part(c[7], 3);
    const uint32_t reach = f2(OpFDiv, f2(OpFSub, feet, part(c[4], 1)), x(kFMin, {ry, f_down}));
    const uint32_t qx = f2(OpFAdd, part(c[4], 0), f2(OpFMul, rx, reach)), qz = f2(OpFAdd, part(c[4], 2), f2(OpFMul, rz, reach));
    const uint32_t n1 = part(c[8], 3), inv_step = part(c[8], 2);
    const uint32_t u = x(kFClamp, {f2(OpFMul, f2(OpFSub, qx, part(c[8], 0)), inv_step), f_zero, n1});
    const uint32_t v = x(kFClamp, {f2(OpFMul, f2(OpFSub, qz, part(c[8], 1)), inv_step), f_zero, n1});
    const uint32_t i0 = x(kFloor, {u}), j0 = x(kFloor, {v});
    const uint32_t i1 = x(kFMin, {f2(OpFAdd, i0, f_one), n1}), j1 = x(kFMin, {f2(OpFAdd, j0, f_one), n1});
    const uint32_t stride = part(c[9], 0), first = part(c[9], 1);
    const uint32_t row0 = f2(OpFAdd, first, f2(OpFMul, j0, stride)), row1 = f2(OpFAdd, first, f2(OpFMul, j1, stride));
    const auto floor_of = [&](uint32_t at) {
        const uint32_t i = bound++, p = bound++, floor_at = bound++;
        t.op(OpConvertFToU, {u32, i, at});
        t.op(OpAccessChain, {ptr_far, p, grid, member[0], i});
        t.op(OpLoad, {f32, floor_at, p});
        return floor_at;
    };
    const auto walk_at = [&](uint32_t row, uint32_t col) {
        const uint32_t floor_at = floor_of(f2(OpFAdd, row, col)), w = bound++;
        const uint32_t d = f2(OpFSub, floor_at, feet);
        t.op(OpSelect, {f32, w, test_of(OpLogicalAnd, test_of(OpFOrdLessThan, d, f_up), test_of(OpFOrdGreaterThan, f2(OpFAdd, d, tol), f_zero)), f_one,
                        f_zero});
        return w;
    };
    const uint32_t fu = f2(OpFSub, u, i0), fv = f2(OpFSub, v, j0);
    const uint32_t top = x(kFMix, {walk_at(row0, i0), walk_at(row0, i1), fu}), bottom = x(kFMix, {walk_at(row1, i0), walk_at(row1, i1), fu});
    const uint32_t pu = x(kFloor, {f2(OpFAdd, x(kFClamp, {f2(OpFMul, f2(OpFSub, wx, part(c[8], 0)), inv_step), f_zero, n1}), f_half)});
    const uint32_t pv = x(kFloor, {f2(OpFAdd, x(kFClamp, {f2(OpFMul, f2(OpFSub, wz, part(c[8], 1)), inv_step), f_zero, n1}), f_half)});
    const uint32_t under = floor_of(f2(OpFAdd, f2(OpFAdd, first, f2(OpFMul, pv, stride)), pu));
    const uint32_t ground = test_of(OpFOrdLessThan, x(kFAbs, {f2(OpFSub, wy, under)}), f_ground);
    const uint32_t walk_cut = bound++;
    const uint32_t walk_f = x(kFClamp, {f2(OpFAdd, f2(OpFMul, f2(OpFSub, x(kFMix, {top, bottom, fv}), f_half), f_sharp), f_half), f_zero, f_one});
    t.op(OpSelect, {f32, walk_cut, ground, f_zero, f2(OpFMul, circle_f, walk_f)});
    const uint32_t cell_x = x(kFMin, {x(kFloor, {f2(OpFMul, fx, f_cell)}), f_cell_max}), cell_y = x(kFMin, {x(kFloor, {f2(OpFMul, fy, f_cell)}), f_cell_max});
    const uint32_t cell = bound++, cell_p = bound++, mask_at = bound++, age = bound++;
    t.op(OpConvertFToU, {u32, cell, f2(OpFAdd, f_mask_base, f2(OpFAdd, cell_x, f2(OpFMul, cell_y, f_cells)))});
    t.op(OpAccessChain, {ptr_mark, cell_p, marks, member[0], cell});
    t.op(OpLoad, {u32, mask_at, cell_p});
    t.op(OpISub, {u32, age, word[2], mask_at});
    const uint32_t recent = test_of(OpLogicalAnd, test_of(OpINotEqual, mask_at, u_zero), test_of(OpULessThanEqual, age, u_recent));
    const uint32_t stacked = test_of(OpLogicalAnd, test_of(OpLogicalAnd, recent, test_of(OpFOrdGreaterThan, walk_cut, f_zero)),
                                     test_of(OpLogicalAnd, above, not_link));
    const auto mark_if = [&](uint32_t when, uint32_t shift) {
        const uint32_t l_mark = bound++, l_marked = bound++;
        t.op(OpSelectionMerge, {l_marked, 0});
        t.op(OpBranchConditional, {when, l_mark, l_marked});
        t.op(OpLabel, {l_mark});
        for (uint32_t i = 0; i < 2; i++) {
            uint32_t at = word[i];
            if (shift) t.op(OpIAdd, {u32, at = bound++, word[i], shift});
            const uint32_t p = bound++;
            t.op(OpAccessChain, {ptr_mark, p, marks, member[0], at});
            t.op(OpStore, {p, word[2 + i]});
        }
        t.op(OpBranch, {l_marked});
        t.op(OpLabel, {l_marked});
    };
    mark_if(covers, 0);
    mark_if(stacked, u_stack);
    const uint32_t l_on = bound++, l_go = bound++, l_after = bound++, l_mask = bound++, l_masked = bound++, l_new = bound++;
    const uint32_t on_abs = x(kFAbs, {on});
    const uint32_t is_on = test_of(OpFOrdGreaterThan, on_abs, f_zero), is_head = test_of(OpFOrdGreaterThan, on, f_zero);
    t.op(OpSelectionMerge, {entry_l0, 0});
    t.op(OpBranchConditional, {is_on, l_on, entry_l0});
    t.op(OpLabel, {l_on});
    const uint32_t picked = bound++;
    t.op(OpSelect, {f32, picked, core, f_one, walk_cut});
    const uint32_t cut = f2(OpFMul, picked, on_abs);
    const uint32_t noise = x(kFract, {f2(OpFMul, x(kFract, {f2(OpFAdd, f2(OpFMul, fx, f_nx), f2(OpFMul, fy, f_ny))}), f_nz)});
    const uint32_t go = test_of(OpLogicalAnd, test_of(OpLogicalAnd, test_of(OpFOrdGreaterThan, cut, noise), not_link), above);
    t.op(OpSelectionMerge, {l_after, 0});
    t.op(OpBranchConditional, {go, l_go, l_after});
    t.op(OpLabel, {l_go});
    t.op(OpSelectionMerge, {l_masked, 0});
    t.op(OpBranchConditional, {is_head, l_mask, l_masked});
    t.op(OpLabel, {l_mask});
    t.op(OpStore, {cell_p, word[2]});
    t.op(OpBranch, {l_masked});
    t.op(OpLabel, {l_masked});
    t.op(OpDemoteToHelperInvocation, {});
    t.op(OpBranch, {l_after});
    t.op(OpLabel, {l_after});
    t.op(OpBranch, {entry_l0});
    t.op(OpLabel, {entry_l0});

    out.clear();
    out.reserve(n + types.size() + decorations.size() + test.size() + 32);
    Out o{out};
    out.insert(out.end(), in.begin(), in.begin() + 5);
    bool in_entry_vars = false;
    for (size_t at = 5; at < n;) {
        const uint32_t count = in[at] >> 16, code = in[at] & 0xffff;
        if (at == last_capability_end && !has_demote) o.op(OpCapability, {kCapDemote});
        if (at == ext_at && !has_demote && !has_ext && version < kSpirv16) o.op_string(OpExtension, {}, kDemoteExt);
        if (at == ext_at && !has_storage_ext && version < kSpirv13) o.op_string(OpExtension, {}, kStorageExt);
        if (at == memory_model_at && new_glsl) o.op_string(OpExtInstImport, {glsl}, kGlsl);
        if (at == types_at) out.insert(out.end(), decorations.begin(), decorations.end());
        if (at == first_function) out.insert(out.end(), types.begin(), types.end());
        if (in_entry_vars && code != OpVariable && code != OpLine && code != OpNoLine) {
            out.insert(out.end(), test.begin(), test.end());
            in_entry_vars = false;
        }
        bool copied = false;
        if (at == entry_at) {   // SPIR-V 1.4 on: every global the entry point uses is in its interface
            const bool with_ubo = version >= kSpirv14;
            const uint32_t more = (with_ubo ? 3 : 0) + (new_frag_coord ? 1 : 0);
            out.push_back((count + more) << 16 | code);
            out.insert(out.end(), in.begin() + at + 1, in.begin() + at + count);
            if (with_ubo) out.push_back(ubo), out.push_back(marks), out.push_back(grid);
            if (new_frag_coord) out.push_back(frag_coord);
            copied = true;
        } else if (code == OpExecutionMode && count >= 3 && in[at + 2] == kEarlyTests) {
            copied = true;
        } else if (at == entry_label_at) {
            o.op(OpLabel, {l_new});
            in_entry_vars = true;
            copied = true;
        }
        if (!copied) out.insert(out.end(), in.begin() + at, in.begin() + at + count);
        at += count;
    }
    out[3] = bound;
    return true;
}


inline bool invert(const float* m, double* inv) {
    double a[16];
    for (int i = 0; i < 16; i++) a[i] = m[i];
    inv[0] = a[5] * a[10] * a[15] - a[5] * a[11] * a[14] - a[9] * a[6] * a[15] + a[9] * a[7] * a[14] + a[13] * a[6] * a[11] - a[13] * a[7] * a[10];
    inv[4] = -a[4] * a[10] * a[15] + a[4] * a[11] * a[14] + a[8] * a[6] * a[15] - a[8] * a[7] * a[14] - a[12] * a[6] * a[11] + a[12] * a[7] * a[10];
    inv[8] = a[4] * a[9] * a[15] - a[4] * a[11] * a[13] - a[8] * a[5] * a[15] + a[8] * a[7] * a[13] + a[12] * a[5] * a[11] - a[12] * a[7] * a[9];
    inv[12] = -a[4] * a[9] * a[14] + a[4] * a[10] * a[13] + a[8] * a[5] * a[14] - a[8] * a[6] * a[13] - a[12] * a[5] * a[10] + a[12] * a[6] * a[9];
    inv[1] = -a[1] * a[10] * a[15] + a[1] * a[11] * a[14] + a[9] * a[2] * a[15] - a[9] * a[3] * a[14] - a[13] * a[2] * a[11] + a[13] * a[3] * a[10];
    inv[5] = a[0] * a[10] * a[15] - a[0] * a[11] * a[14] - a[8] * a[2] * a[15] + a[8] * a[3] * a[14] + a[12] * a[2] * a[11] - a[12] * a[3] * a[10];
    inv[9] = -a[0] * a[9] * a[15] + a[0] * a[11] * a[13] + a[8] * a[1] * a[15] - a[8] * a[3] * a[13] - a[12] * a[1] * a[11] + a[12] * a[3] * a[9];
    inv[13] = a[0] * a[9] * a[14] - a[0] * a[10] * a[13] - a[8] * a[1] * a[14] + a[8] * a[2] * a[13] + a[12] * a[1] * a[10] - a[12] * a[2] * a[9];
    inv[2] = a[1] * a[6] * a[15] - a[1] * a[7] * a[14] - a[5] * a[2] * a[15] + a[5] * a[3] * a[14] + a[13] * a[2] * a[7] - a[13] * a[3] * a[6];
    inv[6] = -a[0] * a[6] * a[15] + a[0] * a[7] * a[14] + a[4] * a[2] * a[15] - a[4] * a[3] * a[14] - a[12] * a[2] * a[7] + a[12] * a[3] * a[6];
    inv[10] = a[0] * a[5] * a[15] - a[0] * a[7] * a[13] - a[4] * a[1] * a[15] + a[4] * a[3] * a[13] + a[12] * a[1] * a[7] - a[12] * a[3] * a[5];
    inv[14] = -a[0] * a[5] * a[14] + a[0] * a[6] * a[13] + a[4] * a[1] * a[14] - a[4] * a[2] * a[13] - a[12] * a[1] * a[6] + a[12] * a[2] * a[5];
    inv[3] = -a[1] * a[6] * a[11] + a[1] * a[7] * a[10] + a[5] * a[2] * a[11] - a[5] * a[3] * a[10] - a[9] * a[2] * a[7] + a[9] * a[3] * a[6];
    inv[7] = a[0] * a[6] * a[11] - a[0] * a[7] * a[10] - a[4] * a[2] * a[11] + a[4] * a[3] * a[10] + a[8] * a[2] * a[7] - a[8] * a[3] * a[6];
    inv[11] = -a[0] * a[5] * a[11] + a[0] * a[7] * a[9] + a[4] * a[1] * a[11] - a[4] * a[3] * a[9] - a[8] * a[1] * a[7] + a[8] * a[3] * a[5];
    inv[15] = a[0] * a[5] * a[10] - a[0] * a[6] * a[9] - a[4] * a[1] * a[10] + a[4] * a[2] * a[9] + a[8] * a[1] * a[6] - a[8] * a[2] * a[5];
    const double det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
    if (!(std::fabs(det) > 1e-30) || !std::isfinite(det)) return false;
    for (int i = 0; i < 16; i++) inv[i] /= det;
    return true;
}

inline bool fill_block(const float* cam, const float* vp, uint32_t w, uint32_t h, const float link[3], float floor, float radius, float edge,
                       float* b) {
    if (cam[0x120 / 4] != (float)w || cam[0x124 / 4] != (float)h || cam[0xa0 / 4] != 0.0f || cam[0xa4 / 4] != 0.0f ||
        cam[0xa8 / 4] != -1.0f || cam[0xac / 4] != 0.0f)
        return false;
    double ivp[16];
    if (!invert(cam + 0x30 / 4, ivp)) return false;
    const double vx = vp[0], vy = vp[1], vw = vp[2], vh = vp[3], zn = vp[4], zf = vp[5];
    if (vw == 0 || vh == 0 || zf == zn) return false;
    const double ax = 2 / vw, bx = -2 * vx / vw - 1, ay = -2 / vh, by = 1 + 2 * vy / vh, az = 2 / (zf - zn), bz = -2 * zn / (zf - zn) - 1;
    const auto col = [&](int j, int r) { return ivp[r * 4 + j]; };
    for (int r = 0; r < 4; r++) {
        b[r] = (float)(col(0, r) * ax);
        b[4 + r] = (float)(col(1, r) * ay);
        b[8 + r] = (float)(col(2, r) * az);
        b[12 + r] = (float)(col(0, r) * bx + col(1, r) * by + col(2, r) * bz + col(3, r));
    }
    if (!(std::fabs(col(2, 3)) > 1e-12)) return false;
    double eye[3], to[3];
    for (int i = 0; i < 3; i++) eye[i] = col(2, i) / col(2, 3);
    to[0] = link[0] - eye[0], to[1] = link[1] + kFocusUp - eye[1], to[2] = link[2] - eye[2];
    const double len = std::sqrt(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
    if (!(len > 0.5 && len < 1000) || !(to[1] < -0.2 * len)) return false;
    for (int i = 0; i < 3; i++) b[16 + i] = (float)eye[i], b[20 + i] = (float)(to[i] / len);
    b[19] = (float)len;
    b[23] = link[1] + floor;
    b[24] = (float)(kMarkRadius / len), b[25] = kMarkMargin, b[26] = 1, b[27] = link[1] + kBodyTop;
    b[28] = (float)(radius * std::clamp(len / kRefLen, (double)kLeastScale, 1.0) / len), b[29] = (float)(len / std::max(edge, 0.01f)), b[30] = link[1], b[31] = kWalkTol;
    b[32] = 0, b[33] = 0, b[34] = 1, b[35] = 0, b[36] = 1, b[37] = 0, b[38] = link[0], b[39] = link[2];
    for (uint32_t i = 0; i < kFoes; i++) b[40 + 4 * i] = 1e9f, b[41 + 4 * i] = 1e9f, b[42 + 4 * i] = 0, b[43 + 4 * i] = 0;
    return true;
}

inline void set_foes(float* b, const float (*foe)[4], uint32_t n) {
    for (uint32_t i = 0; i < n && i < kFoes; i++)
        for (int k = 0; k < 4; k++) b[40 + 4 * i + k] = foe[i][k];
}

// first: the index of sample (0, 0) in binding 2; with no map, n 1 and first an index that holds -1e30
inline void set_places(float* b, float x0, float z0, float step, uint32_t n, uint32_t first) {
    b[32] = x0, b[33] = z0, b[34] = 1 / step, b[35] = (float)(n - 1), b[36] = (float)n, b[37] = (float)first;
}

}   // namespace sv_cut_spirv

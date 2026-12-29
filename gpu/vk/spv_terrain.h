// Terrain ground pick: the nearest-texel test made a stochastic bilinear one, then the texel's second id taken by its weight, its hash new each frame (RX_VK_TERRAIN_DITHER=0: off, 2: a new hash each frame)
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace spv_terrain {

enum : uint32_t {
    OpEntryPoint = 15, OpTypeStruct = 30, OpTypePointer = 32, OpVariable = 59, OpAccessChain = 65, OpDecorate = 71, OpMemberDecorate = 72,
    OpExtInstImport = 11, OpExtInst = 12, OpTypeBool = 20, OpTypeInt = 21, OpTypeFloat = 22, OpConstant = 43, OpFunction = 54,
    OpLoad = 61, OpCompositeConstruct = 80, OpCompositeExtract = 81, OpImageGather = 96, OpConvertFToU = 109,
    OpConvertUToF = 112, OpBitcast = 124, OpFAdd = 129, OpIMul = 132, OpFMul = 133, OpFDiv = 136, OpSelect = 169,
    OpFOrdLessThan = 184, OpFOrdGreaterThan = 186, OpFOrdGreaterThanEqual = 190, OpShiftRightLogical = 194,
    OpBitwiseXor = 198, OpBitwiseAnd = 199, OpPhi = 245, OpLabel = 248, OpSwitch = 251,
};
enum : uint32_t { kFloor = 8, kFMax = 40, kFma = 50, kNMax = 80 };
enum : uint32_t { kBlock = 2, kOffset = 35, kPushConstant = 9 };
constexpr uint32_t kFramePush = 92;   // byte offset of the frame number in the push constants (vk_draw.cpp push_constants)
constexpr uint32_t kHalf = 0x3F000000u, kAddend = 0xBEFF0000u, kSign = 0x80000000u, kIdFlag = 0x3F0079F3u;

struct Result {
    int compares = 0;
    bool weights = false;
    bool frame = false;
};

inline std::vector<uint32_t> dither(const uint32_t* w, size_t n, Result* res = nullptr, bool per_frame = true) {
    if (res) *res = Result{};
    if (n < 5 || w[0] != 0x07230203u) return {};
    const uint32_t bound = w[3];
    std::vector<size_t> def(bound, 0), tdef(bound, 0);
    uint32_t glsl = 0, f32 = 0, u32 = 0, pc_var = 0, pc_ptr = 0;
    size_t first_fn = 0, entry = 0, annot_end = 0;
    for (size_t i = 5; i < n;) {
        const uint32_t op = w[i] & 0xFFFF, len = w[i] >> 16;
        if (!len || i + len > n) return {};
        if (op == OpExtInstImport && len >= 3 && !strcmp((const char*)&w[i + 2], "GLSL.std.450")) glsl = w[i + 1];
        else if (op == OpTypeFloat && len == 3 && w[i + 2] == 32) f32 = w[i + 1];
        else if (op == OpTypeInt && len == 4 && w[i + 2] == 32 && w[i + 3] == 0) u32 = w[i + 1];
        else if (op == OpFunction && !first_fn) first_fn = i;
        if (!first_fn) {
            if (op == OpEntryPoint && !entry) entry = i;
            else if (op == OpDecorate || op == OpMemberDecorate) annot_end = i + len;
            else if (op == OpVariable && len >= 4 && w[i + 3] == kPushConstant) pc_var = w[i + 2], pc_ptr = w[i + 1];
            else if ((op == OpTypePointer || op == OpTypeStruct) && len >= 2 && w[i + 1] < bound) tdef[w[i + 1]] = i;
        }
        switch (op) {
        case OpConstant: case OpExtInst: case OpBitcast: case OpFAdd: case OpBitwiseXor: case OpFOrdGreaterThanEqual:
        case OpFOrdGreaterThan: case OpLoad: case OpCompositeConstruct: case OpCompositeExtract: case OpImageGather:
        case OpSelect: case OpPhi:
            if (len >= 3 && w[i + 2] < bound) def[w[i + 2]] = i;
        }
        i += len;
    }
    if (!glsl || !f32 || !u32 || !first_fn) return {};
    auto op_of = [&](size_t d) { return w[d] & 0xFFFF; };
    auto at = [&](uint32_t id, uint32_t op) -> size_t { return id < bound && def[id] && op_of(def[id]) == op ? def[id] : 0; };
    auto is_const = [&](uint32_t id, uint32_t bits) { const size_t d = at(id, OpConstant); return d && w[d + 3] == bits; };
    auto fma_of = [&](uint32_t id) -> uint32_t {
        const size_t d = at(id, OpFAdd);
        if (!d) return 0;
        for (int s = 0; s < 2; s++) {
            const uint32_t f = w[d + 3 + s], neg = w[d + 4 - s];
            const size_t fm = at(f, OpExtInst);
            if (!fm || (w[fm] >> 16) != 8 || w[fm + 3] != glsl || w[fm + 4] != kFma || !is_const(w[fm + 7], kAddend)) continue;
            const size_t b1 = at(neg, OpBitcast), x = b1 ? at(w[b1 + 3], OpBitwiseXor) : 0;
            if (!x) continue;
            for (int t = 0; t < 2; t++) {
                const size_t b2 = at(w[x + 3 + t], OpBitcast), fl = b2 ? at(w[b2 + 3], OpExtInst) : 0;
                if (fl && is_const(w[x + 4 - t], kSign) && w[fl + 3] == glsl && w[fl + 4] == kFloor && w[fl + 5] == f) return f;
            }
        }
        return 0;
    };
    size_t cmp[2] = {0, 0};
    uint32_t fm[2] = {0, 0};
    int found = 0;
    for (size_t i = first_fn; i < n; i += w[i] >> 16) {
        if (op_of(i) != OpFOrdGreaterThanEqual || (w[i] >> 16) != 5 || !is_const(w[i + 4], kHalf)) continue;
        const uint32_t f = fma_of(w[i + 3]);
        if (!f) continue;
        if (found == 2) return {};
        cmp[found] = i, fm[found++] = f;
    }
    if (found != 2 || fm[0] == fm[1]) return {};
    const size_t lo = def[fm[0]] < def[fm[1]] ? def[fm[0]] : def[fm[1]];
    const size_t last_fma = def[fm[0]] > def[fm[1]] ? def[fm[0]] : def[fm[1]];
    if (last_fma > cmp[0]) return {};
    for (size_t i = lo; i < cmp[1]; i += w[i] >> 16)
        if (op_of(i) == OpLabel) return {};
    const uint32_t uv[2] = {w[def[fm[0]] + 5], w[def[fm[1]] + 5]};

    auto gather_of = [&](uint32_t id, uint32_t* comp) -> size_t {
        std::vector<uint32_t> todo{id}, seen;
        size_t g = 0;
        uint32_t c = ~0u;
        while (!todo.empty() && seen.size() < 64) {
            const uint32_t x = todo.back();
            todo.pop_back();
            bool dup = false;
            for (uint32_t s : seen) dup |= s == x;
            if (dup || x >= bound || !def[x]) continue;
            seen.push_back(x);
            const size_t d = def[x];
            const uint32_t op = op_of(d), len = w[d] >> 16;
            if (op == OpPhi)
                for (uint32_t k = 3; k + 1 < len; k += 2) todo.push_back(w[d + k]);
            else if (op == OpSelect) todo.push_back(w[d + 4]), todo.push_back(w[d + 5]);
            else if (op == OpBitcast) todo.push_back(w[d + 3]);
            else if (op == OpCompositeExtract && len == 5 && at(w[d + 3], OpImageGather)) {
                const size_t gd = def[w[d + 3]];
                const size_t cc = at(w[gd + 5], OpConstant);
                if ((w[gd] >> 16) != 6 || !cc) return 0;
                if (g && (g != gd)) return 0;
                g = gd, c = w[cc + 3];
            }
        }
        if (comp) *comp = c;
        return g;
    };
    size_t idcheck = 0;
    uint32_t A = 0, B = 0;
    size_t gA = 0, gB = 0;
    for (size_t i = cmp[1]; i < n; i += w[i] >> 16) {
        if (op_of(i) != OpFOrdGreaterThan || (w[i] >> 16) != 5 || !is_const(w[i + 4], kIdFlag)) continue;
        const size_t mx = at(w[i + 3], OpExtInst);
        if (!mx || (w[mx] >> 16) != 7 || w[mx + 3] != glsl || w[mx + 4] != kNMax) continue;
        const size_t ba = at(w[mx + 5], OpBitcast), bb = at(w[mx + 6], OpBitcast);
        if (!ba || !bb) continue;
        uint32_t ca = 0, cb = 0;
        const size_t ga = gather_of(w[ba + 3], &ca), gb = gather_of(w[bb + 3], &cb);
        if (!ga || !gb || ca != 0 || cb != 1) continue;
        idcheck = i, A = w[ba + 3], B = w[bb + 3], gA = ga, gB = gb;
        break;
    }
    size_t ins = 0;
    uint32_t coord_ty = 0, vec4_ty = 0, bool_ty = w[cmp[0] + 1], img_ptr = 0, img_ty = 0;
    int ucmp = -1;
    if (idcheck) {
        const size_t cc = at(w[gA + 4], OpCompositeConstruct), ccB = at(w[gB + 4], OpCompositeConstruct);
        const size_t ld = at(w[gA + 3], OpLoad), ldB = at(w[gB + 3], OpLoad);
        if (cc && ccB && ld && ldB && (w[cc] >> 16) == 6 && w[ldB + 3] == w[ld + 3] && w[ccB + 3] == w[cc + 3] && w[ccB + 4] == w[cc + 4]) {
            coord_ty = w[cc + 1], vec4_ty = w[gA + 1], img_ty = w[ld + 1], img_ptr = w[ld + 3];
            for (int k = 0; k < 2; k++)
                if (w[cc + 3] == uv[k] && w[cc + 4] == uv[1 - k]) ucmp = k;
        }
        const size_t later = def[A] > def[B] ? def[A] : def[B];
        ins = later + (w[later] >> 16);
        while (ins < n && op_of(ins) == OpPhi) ins += w[ins] >> 16;
        if (ucmp < 0 || ins <= cmp[1] || ins > idcheck) ins = 0;
    }

    uint32_t next = bound;
    std::vector<uint32_t> consts;
    auto constant = [&](uint32_t type, uint32_t bits) {
        const uint32_t id = next++;
        consts.insert(consts.end(), {(4u << 16) | OpConstant, type, id, bits});
        return id;
    };
    std::vector<uint32_t> code;
    auto inst = [&](std::vector<uint32_t>& to, uint32_t op, uint32_t type, std::initializer_list<uint32_t> args) {
        const uint32_t id = next++;
        to.push_back((uint32_t)(3 + args.size()) << 16 | op);
        to.push_back(type), to.push_back(id);
        to.insert(to.end(), args);
        return id;
    };
    const uint32_t cell_f = constant(f32, 0x42000000u), c1024 = constant(f32, 0x44800000u), cinv = constant(f32, 0x37800000u);   // 32 speckles a texel
    const uint32_t k1 = constant(u32, 0x8DA6B343u), k2 = constant(u32, 0xD8163841u), k3 = constant(u32, 0x7FEB352Du),
                   k4 = constant(u32, 0x846CA68Bu), s15 = constant(u32, 15), s16 = constant(u32, 16), m16 = constant(u32, 0xFFFFu);
    auto cell = [&](uint32_t f) {
        const uint32_t a = inst(code, OpFMul, f32, {f, cell_f}), b = inst(code, OpFAdd, f32, {a, c1024});
        return inst(code, OpConvertFToU, u32, {inst(code, OpExtInst, f32, {glsl, kFloor, b})});
    };
    std::vector<uint32_t> annots;
    size_t pc_struct_at = 0;
    uint32_t pc_struct = 0, new_block = 0, frame = 0;
    bool frame_ok = per_frame && entry && annot_end;
    if (frame_ok && pc_var) {
        const size_t pp = pc_ptr < bound ? tdef[pc_ptr] : 0;
        pc_struct = pp && op_of(pp) == OpTypePointer ? w[pp + 3] : 0;
        pc_struct_at = pc_struct && pc_struct < bound ? tdef[pc_struct] : 0;
        if (!pc_struct_at || op_of(pc_struct_at) != OpTypeStruct) frame_ok = false;
        for (size_t i = 5; frame_ok && i < first_fn; i += w[i] >> 16)
            if (op_of(i) == OpMemberDecorate && w[i + 1] == pc_struct && w[i + 3] == kOffset && w[i + 4] + 4 > kFramePush) frame_ok = false;
    }
    if (frame_ok) {
        uint32_t member = 0;
        if (pc_var) {
            member = (w[pc_struct_at] >> 16) - 2;
            annots.insert(annots.end(), {(5u << 16) | OpMemberDecorate, pc_struct, member, kOffset, kFramePush});
        } else {
            new_block = next++;
            const uint32_t ptr = next++;
            pc_var = next++;
            consts.insert(consts.end(), {(3u << 16) | OpTypeStruct, new_block, u32, (4u << 16) | OpTypePointer, ptr, kPushConstant, new_block,
                                         (4u << 16) | OpVariable, ptr, pc_var, kPushConstant});
            annots.insert(annots.end(), {(3u << 16) | OpDecorate, new_block, kBlock, (5u << 16) | OpMemberDecorate, new_block, 0, kOffset, kFramePush});
        }
        const uint32_t ptr_u32 = next++;
        consts.insert(consts.end(), {(4u << 16) | OpTypePointer, ptr_u32, kPushConstant, u32});
        const uint32_t cm = constant(u32, member);
        frame = inst(code, OpLoad, u32, {inst(code, OpAccessChain, ptr_u32, {pc_var, cm})});
    }
    const uint32_t ua = cell(fm[0]), ub = cell(fm[1]);
    uint32_t h = inst(code, OpBitwiseXor, u32, {inst(code, OpIMul, u32, {ua, k1}), inst(code, OpIMul, u32, {ub, k2})});
    if (frame) h = inst(code, OpBitwiseXor, u32, {h, inst(code, OpIMul, u32, {frame, constant(u32, 0x9E3779B9u)})});
    h = inst(code, OpBitwiseXor, u32, {h, inst(code, OpShiftRightLogical, u32, {h, s16})});
    h = inst(code, OpIMul, u32, {h, k3});
    h = inst(code, OpBitwiseXor, u32, {h, inst(code, OpShiftRightLogical, u32, {h, s15})});
    h = inst(code, OpIMul, u32, {h, k4});
    h = inst(code, OpBitwiseXor, u32, {h, inst(code, OpShiftRightLogical, u32, {h, s16})});
    const uint32_t r0 = inst(code, OpFMul, f32, {inst(code, OpConvertUToF, f32, {inst(code, OpBitwiseAnd, u32, {h, m16})}), cinv});
    const uint32_t r1 = inst(code, OpFMul, f32, {inst(code, OpConvertUToF, f32, {inst(code, OpShiftRightLogical, u32, {h, s16})}), cinv});
    uint32_t h2 = inst(code, OpIMul, u32, {h, k3});
    h2 = inst(code, OpBitwiseXor, u32, {h2, inst(code, OpShiftRightLogical, u32, {h2, s16})});
    const uint32_t r2 = inst(code, OpFMul, f32, {inst(code, OpConvertUToF, f32, {inst(code, OpShiftRightLogical, u32, {h2, s16})}), cinv});

    std::vector<uint32_t> pick;
    uint32_t nA = 0, nB = 0;
    if (ins) {
        const uint32_t one = constant(f32, 0x3F800000u), tiny = constant(f32, 0x358637BDu), c0 = constant(u32, 0), c1 = constant(u32, 1);
        const uint32_t bx = w[cmp[ucmp] + 2], by = w[cmp[1 - ucmp] + 2];
        const uint32_t xyz = inst(pick, OpCompositeConstruct, coord_ty, {uv[ucmp], uv[1 - ucmp], one});
        auto chosen = [&](uint32_t comp) {
            const uint32_t img = inst(pick, OpLoad, img_ty, {img_ptr});
            const uint32_t g = inst(pick, OpImageGather, vec4_ty, {img, xyz, comp});
            uint32_t e[4];
            for (uint32_t k = 0; k < 4; k++) e[k] = inst(pick, OpCompositeExtract, f32, {g, k});
            const uint32_t top = inst(pick, OpSelect, f32, {bx, e[1], e[0]}), bottom = inst(pick, OpSelect, f32, {bx, e[2], e[3]});
            return inst(pick, OpSelect, f32, {by, top, bottom});
        };
        const uint32_t w0 = chosen(c0), w1 = chosen(c1);
        const uint32_t sum = inst(pick, OpExtInst, f32, {glsl, kFMax, inst(pick, OpFAdd, f32, {w0, w1}), tiny});
        const uint32_t take = inst(pick, OpFOrdLessThan, bool_ty, {r2, inst(pick, OpFDiv, f32, {w1, sum})});
        const uint32_t uty = w[def[A] + 1];
        nA = inst(pick, OpSelect, uty, {take, B, A});
        nB = inst(pick, OpSelect, uty, {take, A, B});
    }

    std::vector<uint32_t> out;
    out.reserve(n + annots.size() + consts.size() + code.size() + pick.size() + 2);
    out.insert(out.end(), w, w + 5);
    for (size_t i = 5; i < first_fn;) {
        const uint32_t len = w[i] >> 16;
        if (i == annot_end) out.insert(out.end(), annots.begin(), annots.end());
        const size_t start = out.size();
        out.insert(out.end(), w + i, w + i + len);
        if (frame && i == pc_struct_at && !new_block) out.push_back(u32), out[start] += 1u << 16;
        if (new_block && i == entry && w[1] >= 0x00010400u) out.push_back(pc_var), out[start] += 1u << 16;
        i += len;
    }
    if (annot_end == first_fn) out.insert(out.end(), annots.begin(), annots.end());
    out.insert(out.end(), consts.begin(), consts.end());
    for (size_t i = first_fn; i < n;) {
        const uint32_t op = op_of(i), len = w[i] >> 16;
        if (i == cmp[0]) out.insert(out.end(), code.begin(), code.end());
        if (ins && i == ins) out.insert(out.end(), pick.begin(), pick.end());
        const size_t start = out.size();
        out.insert(out.end(), w + i, w + i + len);
        if (i == cmp[0]) out[start + 4] = r0;
        if (i == cmp[1]) out[start + 4] = r1;
        if (ins && i >= ins)
            for (uint32_t k = 1; k < len; k++) {
                if ((op == OpExtInst && k == 4) || (op == OpCompositeExtract && k >= 4) || (op == OpSwitch && k >= 3 && k % 2)) continue;
                if (out[start + k] == A) out[start + k] = nA;
                else if (out[start + k] == B) out[start + k] = nB;
            }
        i += len;
    }
    out[3] = next;
    if (res) res->compares = 2, res->weights = ins != 0, res->frame = frame != 0;
    return out;
}

}  // namespace spv_terrain

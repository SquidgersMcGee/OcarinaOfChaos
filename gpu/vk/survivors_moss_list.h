// ((Survivors) the moss cell list past the game's 4096 entries: the cull programs' SPIR-V and the moss task stage's)
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace survivors_moss_list {

constexpr uint64_t kCullKeys[3] = {0x5bd634dade3ab392ull, 0xa54f19e927d8faefull, 0xb612216258832b9cull};
constexpr uint64_t kSurvivorsCull = 0x5355525643554c4cull;
constexpr uint32_t kGameCap = 4096;
constexpr uint32_t kBig = 16384;                        // entries per list
constexpr uint64_t kSecondList = 24576;                 // bytes from the first list's reader address to the second's
constexpr uint64_t kTrash = 64;
constexpr uint64_t kRegion[4] = {4096, 4096 + 0x11000, 4096 + 2 * 0x11000, 4096 + 3 * 0x11000};   // the lists at words 0..3
constexpr uint64_t kRegionBytes = 0x11000;
constexpr uint64_t kBufferBytes = 4096 + 4 * 0x11000;   // u64 words 0, 1: the moss task stage's two lists; 2, 3: the turf blade programs'
constexpr uint32_t kPushOffset = 56;                    // the buffer's device address, in the cull and blade programs' push constants

inline bool game_cull(uint64_t key) { return key == kCullKeys[0] || key == kCullKeys[1] || key == kCullKeys[2]; }
inline bool survivors_cull(uint64_t key) { return game_cull(key ^ kSurvivorsCull); }
// the simulated turf's blade programs and the c0 offset of the turf cell list each reads
constexpr float kTurfReach = 3.0f;   // multiple of the game's turf distance
constexpr uint64_t kBladeKeys[2] = {0xd5a9475f2790532eull, 0xbdcc9ddf7ca7cabdull};
constexpr uint32_t kBladeListOffset[2] = {0x50, 0x40};
inline bool game_blade(uint64_t key) { return key == kBladeKeys[0] || key == kBladeKeys[1]; }
inline bool survivors_blade(uint64_t key) { return game_blade(key ^ kSurvivorsCull); }
inline uint32_t blade_list_offset(uint64_t survivors_key) {
    return (survivors_key ^ kSurvivorsCull) == kBladeKeys[0] ? kBladeListOffset[0] : kBladeListOffset[1];
}
// the moss programs' keys in a Survivors level (vk_shader.cpp kMossKeys ^ kSurvivorsMoss)
inline bool survivors_moss_reader(uint64_t key) {
    return key == (0x43ec86f35fd937b9ull ^ 0x5355525649564f52ull) || key == (0x8a8304edb7bdf4bfull ^ 0x5355525649564f52ull);
}

namespace detail {
enum : uint32_t {
    OpExtInstImport = 11, OpExtInst = 12, OpTypeBool = 20, OpTypeInt = 21, OpTypeFloat = 22, OpTypeVector = 23, OpTypeStruct = 30,
    OpTypePointer = 32, OpConstant = 43, OpFunction = 54, OpFunctionEnd = 56, OpFunctionCall = 57, OpVariable = 59, OpLoad = 61,
    OpStore = 62, OpAccessChain = 65, OpDecorate = 71, OpMemberDecorate = 72, OpUConvert = 113, OpConvertUToPtr = 120, OpBitcast = 124,
    OpIAdd = 128, OpFAdd = 129, OpISub = 130, OpFSub = 131, OpFMul = 133, OpLogicalOr = 166, OpLogicalAnd = 167, OpSelect = 169, OpIEqual = 170, OpINotEqual = 171,
    OpUGreaterThan = 172, OpUGreaterThanEqual = 174, OpULessThan = 176, OpShiftRightLogical = 194, OpShiftLeftLogical = 196,
    OpBitwiseAnd = 199, OpPhi = 245, OpLabel = 248, OpTypeVoid = 19,
};
constexpr uint32_t kUniform = 2, kPushConstant = 9, kPhysical = 5349, kOffset = 35, kAligned = 2, kUMin = 38, kFma = 50;

using Ins = std::vector<uint32_t>;
struct Module {
    std::vector<uint32_t> head;
    std::vector<Ins> ins;
    uint32_t& bound() { return head[3]; }
};
inline bool parse(const std::vector<uint32_t>& w, Module& m) {
    if (w.size() < 5 || w[0] != 0x07230203u) return false;
    m.head.assign(w.begin(), w.begin() + 5);
    for (size_t i = 5; i < w.size();) {
        const uint32_t n = w[i] >> 16;
        if (!n || i + n > w.size()) return false;
        m.ins.emplace_back(w.begin() + (std::ptrdiff_t)i, w.begin() + (std::ptrdiff_t)(i + n));
        i += n;
    }
    return true;
}
inline std::vector<uint32_t> write(const Module& m) {
    std::vector<uint32_t> w = m.head;
    for (const Ins& x : m.ins) w.insert(w.end(), x.begin(), x.end());
    return w;
}
inline uint32_t op(const Ins& x) { return x[0] & 0xffff; }
inline Ins make(uint32_t opcode, std::initializer_list<uint32_t> args) {
    Ins x{0};
    x.insert(x.end(), args.begin(), args.end());
    x[0] = opcode | (uint32_t)x.size() << 16;
    return x;
}
/// The id an instruction defines, or 0
inline uint32_t result(const Ins& x) {
    switch (op(x)) {
    case OpExtInstImport: case OpTypeVoid: case OpTypeBool: case OpTypeInt: case OpTypeVector: case OpTypeStruct: case OpTypePointer:
    case OpLabel:
        return x[1];
    case OpConstant: case OpVariable: case OpFunction: case OpFunctionCall: case OpExtInst: case OpLoad: case OpAccessChain:
    case OpUConvert: case OpConvertUToPtr: case OpBitcast: case OpIAdd: case OpISub: case OpFAdd: case OpFSub: case OpFMul:
    case OpLogicalOr: case OpLogicalAnd:
    case OpSelect: case OpIEqual: case OpINotEqual: case OpUGreaterThan: case OpUGreaterThanEqual: case OpULessThan:
    case OpShiftRightLogical: case OpShiftLeftLogical: case OpBitwiseAnd: case OpPhi:
        return x.size() > 2 ? x[2] : 0;
    default:
        return 0;
    }
}

struct Builder {
    Module& m;
    std::unordered_map<uint32_t, size_t> defs;
    size_t globals_end = 0;   // the first OpFunction
    std::vector<Ins> new_globals;
    uint32_t u32 = 0, u64 = 0, boolean = 0, voidt = 0;

    explicit Builder(Module& mod) : m(mod) {
        for (size_t i = 0; i < m.ins.size(); i++)
            if (op(m.ins[i]) == OpFunction) { globals_end = i; break; }
        for (size_t i = 0; i < globals_end; i++) {
            const Ins& x = m.ins[i];
            if (op(x) == OpTypeInt && x[3] == 0 && x[2] == 32) u32 = x[1];
            if (op(x) == OpTypeInt && x[3] == 0 && x[2] == 64) u64 = x[1];
            if (op(x) == OpTypeBool) boolean = x[1];
            if (op(x) == OpTypeVoid) voidt = x[1];
        }
        for (size_t i = 0; i < m.ins.size(); i++)
            if (const uint32_t r = result(m.ins[i])) defs[r] = i;
    }
    uint32_t id() { return m.bound()++; }
    const Ins* def(uint32_t v) const {
        const auto it = defs.find(v);
        return it == defs.end() ? nullptr : &m.ins[it->second];
    }
    bool is_c32(uint32_t v, uint32_t value) const {
        const Ins* d = def(v);
        return d && op(*d) == OpConstant && d->size() == 4 && (*d)[1] == u32 && (*d)[3] == value;
    }
    uint32_t global(Ins x) {
        new_globals.push_back(std::move(x));
        return result(new_globals.back());
    }
    uint32_t c32(uint32_t v) {
        for (size_t i = 0; i < globals_end; i++)
            if (op(m.ins[i]) == OpConstant && m.ins[i].size() == 4 && m.ins[i][1] == u32 && m.ins[i][3] == v) return m.ins[i][2];
        for (const Ins& x : new_globals)
            if (op(x) == OpConstant && x.size() == 4 && x[1] == u32 && x[3] == v) return x[2];
        return global(make(OpConstant, {u32, id(), v}));
    }
    uint32_t c64(uint64_t v) {
        const uint32_t lo = (uint32_t)v, hi = (uint32_t)(v >> 32);
        for (size_t i = 0; i < globals_end; i++)
            if (op(m.ins[i]) == OpConstant && m.ins[i].size() == 5 && m.ins[i][1] == u64 && m.ins[i][3] == lo && m.ins[i][4] == hi) return m.ins[i][2];
        for (const Ins& x : new_globals)
            if (op(x) == OpConstant && x.size() == 5 && x[1] == u64 && x[3] == lo && x[4] == hi) return x[2];
        return global(make(OpConstant, {u64, id(), lo, hi}));
    }
    uint32_t ptr(uint32_t storage, uint32_t pointee) {
        for (size_t i = 0; i < globals_end; i++)
            if (op(m.ins[i]) == OpTypePointer && m.ins[i][2] == storage && m.ins[i][3] == pointee) return m.ins[i][1];
        for (const Ins& x : new_globals)
            if (op(x) == OpTypePointer && x[2] == storage && x[3] == pointee) return x[1];
        return global(make(OpTypePointer, {id(), storage, pointee}));
    }
};
struct Code {
    Builder& b;
    std::vector<Ins> out;
    uint32_t add(uint32_t opcode, uint32_t type, std::initializer_list<uint32_t> args) {
        const uint32_t r = b.id();
        Ins x{0, type, r};
        x.insert(x.end(), args.begin(), args.end());
        x[0] = opcode | (uint32_t)x.size() << 16;
        out.push_back(std::move(x));
        return r;
    }
};
}  // namespace detail

// Cull program: caps become kBig for the moss kind; list writes also go to the buffer's region for that list
inline std::string patch_cull(std::vector<uint32_t>& spv) {
    using namespace detail;
    Module m;
    if (!parse(spv, m)) return "not SPIR-V";
    Builder b(m);
    if (!b.u32 || !b.u64 || !b.boolean || !b.voidt || !b.globals_end) return "types not found";
    uint32_t glsl = 0;
    for (size_t i = 0; i < b.globals_end; i++)
        if (op(m.ins[i]) == OpExtInstImport) {
            const char* name = reinterpret_cast<const char*>(&m.ins[i][2]);
            if (std::string(name, strnlen(name, (m.ins[i].size() - 2) * 4)) == "GLSL.std.450") glsl = m.ins[i][1];
        }
    // the kind K: its c4 table entry read as (K << 4 + 224) >> 3
    uint32_t kind = 0, chain_type = 0, chain_base = 0, chain_member = 0;
    for (const Ins& x : m.ins) {
        if (op(x) != OpAccessChain || x.size() != 6) continue;
        const Ins* var = b.def(x[3]);
        if (!var || op(*var) != OpVariable || (*var)[3] != kUniform) continue;
        const Ins* shr = b.def(x[5]);
        if (!shr || op(*shr) != OpShiftRightLogical || !b.is_c32((*shr)[4], 3)) continue;
        const Ins* add = b.def((*shr)[3]);
        if (!add || op(*add) != OpIAdd) continue;
        const uint32_t s = b.is_c32((*add)[4], 224) ? (*add)[3] : b.is_c32((*add)[3], 224) ? (*add)[4] : 0;
        const Ins* shl = s ? b.def(s) : nullptr;
        if (!shl || op(*shl) != OpShiftLeftLogical || !b.is_c32((*shl)[4], 4)) continue;
        if (kind && kind != (*shl)[3]) return "two kinds";
        kind = (*shl)[3], chain_type = x[1], chain_base = x[3], chain_member = x[4];
    }
    if (!kind) return "no kind";
    const Ins* pt = nullptr;
    for (const Ins& x : m.ins)
        if (op(x) == OpTypePointer && x[1] == chain_type) pt = &x;
    if (!pt) return "no entry type";
    const uint32_t entry_type = (*pt)[3];
    const size_t at_kind = b.defs.count(kind) ? b.defs[kind] : 0;
    size_t fn_end = 0;
    for (size_t i = at_kind; i < m.ins.size(); i++)
        if (op(m.ins[i]) == OpFunctionEnd) { fn_end = i; break; }
    if (!at_kind || at_kind < b.globals_end || !fn_end) return "kind not in a function";
    size_t after_kind = at_kind + 1;
    while (after_kind < fn_end && op(m.ins[after_kind]) == OpPhi) after_kind++;
    // the push constants' block: one more member, a u64 at kPushOffset
    uint32_t pc_var = 0, pc_struct = 0;
    for (size_t i = 0; i < b.globals_end; i++)
        if (op(m.ins[i]) == OpVariable && m.ins[i][3] == kPushConstant) {
            pc_var = m.ins[i][2];
            const Ins* p = b.def(m.ins[i][1]);
            if (p) pc_struct = (*p)[3];
        }
    size_t at_struct = 0;
    for (size_t i = 0; i < b.globals_end; i++)
        if (op(m.ins[i]) == OpTypeStruct && m.ins[i][1] == pc_struct) at_struct = i;
    if (!pc_var || !at_struct) return "no push constants";
    const uint32_t member = (uint32_t)m.ins[at_struct].size() - 2;
    // the caps
    std::vector<size_t> ges, mins;
    for (size_t i = after_kind; i < fn_end; i++) {
        const Ins& x = m.ins[i];
        if (op(x) == OpUGreaterThanEqual && b.is_c32(x[4], kGameCap)) ges.push_back(i);
        if (op(x) == OpExtInst && x.size() == 7 && x[3] == glsl && x[4] == kUMin && b.is_c32(x[6], kGameCap)) mins.push_back(i);
    }
    for (size_t i = b.globals_end; i < after_kind; i++) {
        const Ins& x = m.ins[i];
        if ((op(x) == OpUGreaterThanEqual && b.is_c32(x[4], kGameCap)) ||
            (op(x) == OpExtInst && x.size() == 7 && x[4] == kUMin && b.is_c32(x[6], kGameCap)))
            return "a cap before the kind";
    }
    if (ges.empty() || mins.empty()) return "caps not found";
    // each compare's write: the next void call of (u64, u32) after it, before the next compare
    std::vector<size_t> calls;
    for (size_t k = 0; k < ges.size(); k++) {
        const size_t end = k + 1 < ges.size() ? ges[k + 1] : fn_end;
        size_t found = 0;
        for (size_t i = ges[k] + 1; i < end && !found; i++) {
            const Ins& x = m.ins[i];
            if (op(x) != OpFunctionCall || x.size() != 6 || x[1] != b.voidt) continue;
            const Ins* a = b.def(x[4]);
            if (a && (*a)[1] == b.u64) found = i;
        }
        if (!found) return "a compare without its write";
        calls.push_back(found);
    }

    const uint32_t c_big = b.c32(kBig), c_cap = b.c32(kGameCap), c_3 = b.c32(3), c_4 = b.c32(4), c_224 = b.c32(224),
                   c_member = b.c32(member), c_4095 = b.c32(kGameCap - 1);
    const uint32_t l_0 = b.c64(0), l_2 = b.c64(2), l_8 = b.c64(8), l_15 = b.c64(15), l_64 = b.c64(64), l_second = b.c64(kSecondList),
                   l_trash = b.c64(kTrash), l_region0 = b.c64(kRegion[0]), l_region1 = b.c64(kRegion[1]),
                   l_region2 = b.c64(kRegion[2]), l_region3 = b.c64(kRegion[3]), l_16 = b.c64(16), l_24 = b.c64(24);
    const uint32_t p_pc = b.ptr(kPushConstant, b.u64), p_u64 = b.ptr(kPhysical, b.u64), p_u32 = b.ptr(kPhysical, b.u32);

    Code k{b};
    const uint32_t pc = k.add(OpAccessChain, p_pc, {pc_var, c_member});
    const uint32_t P = k.add(OpLoad, b.u64, {pc});
    const uint32_t tm_ptr = k.add(OpConvertUToPtr, p_u64, {P});
    const uint32_t tm = k.add(OpLoad, b.u64, {tm_ptr, kAligned, 8});
    const uint32_t l1_at = k.add(OpIAdd, b.u64, {P, l_8});
    const uint32_t l1_ptr = k.add(OpConvertUToPtr, p_u64, {l1_at});
    const uint32_t l1 = k.add(OpLoad, b.u64, {l1_ptr, kAligned, 8});
    const uint32_t sh = k.add(OpShiftLeftLogical, b.u32, {kind, c_4});
    const uint32_t ad = k.add(OpIAdd, b.u32, {sh, c_224});
    const uint32_t ix = k.add(OpShiftRightLogical, b.u32, {ad, c_3});
    const uint32_t ec = k.add(OpAccessChain, chain_type, {chain_base, chain_member, ix});
    const uint32_t e2 = k.add(OpLoad, entry_type, {ec});
    const uint32_t e = k.add(OpBitcast, b.u64, {e2});
    const uint32_t e_second = k.add(OpIAdd, b.u64, {e, l_second});
    const uint32_t m1 = k.add(OpIEqual, b.boolean, {e, tm});
    const uint32_t m2 = k.add(OpIEqual, b.boolean, {e_second, tm});
    const uint32_t m3 = k.add(OpIEqual, b.boolean, {e, l1});
    const uint32_t m4 = k.add(OpIEqual, b.boolean, {e_second, l1});
    const uint32_t live = k.add(OpINotEqual, b.boolean, {tm, l_0});
    const uint32_t l1_live = k.add(OpINotEqual, b.boolean, {l1, l_0});
    const uint32_t m12 = k.add(OpLogicalOr, b.boolean, {m1, m2});
    const uint32_t m34 = k.add(OpLogicalOr, b.boolean, {m3, m4});
    const uint32_t m34_live = k.add(OpLogicalAnd, b.boolean, {m34, l1_live});
    const uint32_t either = k.add(OpLogicalOr, b.boolean, {m12, m34_live});
    const uint32_t moss = k.add(OpLogicalAnd, b.boolean, {either, live});
    const uint32_t t2_at = k.add(OpIAdd, b.u64, {P, l_16});
    const uint32_t t2_ptr = k.add(OpConvertUToPtr, p_u64, {t2_at});
    const uint32_t t2 = k.add(OpLoad, b.u64, {t2_ptr, kAligned, 8});
    const uint32_t t3_at = k.add(OpIAdd, b.u64, {P, l_24});
    const uint32_t t3_ptr = k.add(OpConvertUToPtr, p_u64, {t3_at});
    const uint32_t t3 = k.add(OpLoad, b.u64, {t3_ptr, kAligned, 8});
    const uint32_t t2_live = k.add(OpINotEqual, b.boolean, {t2, l_0});
    const uint32_t t3_live = k.add(OpINotEqual, b.boolean, {t3, l_0});
    const uint32_t n5 = k.add(OpIEqual, b.boolean, {e, t2});
    const uint32_t n6 = k.add(OpIEqual, b.boolean, {e_second, t2});
    const uint32_t n7 = k.add(OpIEqual, b.boolean, {e, t3});
    const uint32_t n8 = k.add(OpIEqual, b.boolean, {e_second, t3});
    const uint32_t n56 = k.add(OpLogicalOr, b.boolean, {n5, n6});
    const uint32_t n78 = k.add(OpLogicalOr, b.boolean, {n7, n8});
    const uint32_t n56_live = k.add(OpLogicalAnd, b.boolean, {n56, t2_live});
    const uint32_t n78_live = k.add(OpLogicalAnd, b.boolean, {n78, t3_live});
    const uint32_t turf = k.add(OpLogicalOr, b.boolean, {n56_live, n78_live});
    const uint32_t big = k.add(OpLogicalOr, b.boolean, {moss, turf});
    const uint32_t cap = k.add(OpSelect, b.u32, {big, c_big, c_cap});
    const uint32_t intra = k.add(OpBitwiseAnd, b.u64, {tm, l_15});
    const uint32_t trash = k.add(OpIAdd, b.u64, {P, l_trash});

    for (size_t i : ges) m.ins[i][4] = cap;
    for (size_t i : mins) m.ins[i][6] = cap;

    std::vector<std::pair<size_t, std::vector<Ins>>> inserts;
    inserts.push_back({after_kind, std::move(k.out)});
    for (size_t c = 0; c < calls.size(); c++) {
        Ins& call = m.ins[calls[c]];
        const uint32_t x = m.ins[ges[c]][3], addr = call[4], value = call[5];
        Code w{b};
        const uint32_t x64 = w.add(OpUConvert, b.u64, {x});
        const uint32_t x4 = w.add(OpShiftLeftLogical, b.u64, {x64, l_2});
        const uint32_t base = w.add(OpISub, b.u64, {addr, x4});
        const uint32_t reader = w.add(OpISub, b.u64, {base, l_64});
        const uint32_t same = w.add(OpIEqual, b.boolean, {reader, tm});
        const uint32_t o1 = w.add(OpIEqual, b.boolean, {reader, l1});
        const uint32_t other = w.add(OpLogicalAnd, b.boolean, {o1, l1_live});
        const uint32_t any = w.add(OpLogicalOr, b.boolean, {same, other});
        const uint32_t ours_moss = w.add(OpLogicalAnd, b.boolean, {any, live});
        const uint32_t q2a = w.add(OpIEqual, b.boolean, {reader, t2});
        const uint32_t q2 = w.add(OpLogicalAnd, b.boolean, {q2a, t2_live});
        const uint32_t q3a = w.add(OpIEqual, b.boolean, {reader, t3});
        const uint32_t q3 = w.add(OpLogicalAnd, b.boolean, {q3a, t3_live});
        const uint32_t ours_turf = w.add(OpLogicalOr, b.boolean, {q2, q3});
        const uint32_t ours = w.add(OpLogicalOr, b.boolean, {ours_moss, ours_turf});
        const uint32_t fits = w.add(OpULessThan, b.boolean, {x, c_big});
        const uint32_t list = w.add(OpLogicalAnd, b.boolean, {ours, fits});
        const uint32_t region = w.add(OpSelect, b.u64, {same, l_region0, l_region1});
        const uint32_t a1 = w.add(OpIAdd, b.u64, {P, region});
        const uint32_t a2 = w.add(OpIAdd, b.u64, {a1, intra});
        const uint32_t a3 = w.add(OpIAdd, b.u64, {a2, l_64});
        const uint32_t a4 = w.add(OpIAdd, b.u64, {a3, x4});
        const uint32_t region_t = w.add(OpSelect, b.u64, {q2, l_region2, l_region3});
        const uint32_t b1 = w.add(OpIAdd, b.u64, {P, region_t});
        const uint32_t b2 = w.add(OpIAdd, b.u64, {b1, l_64});
        const uint32_t b3 = w.add(OpIAdd, b.u64, {b2, x4});
        const uint32_t at = w.add(OpSelect, b.u64, {ours_turf, b3, a4});
        const uint32_t dst = w.add(OpSelect, b.u64, {list, at, trash});
        const uint32_t dp = w.add(OpConvertUToPtr, p_u32, {dst});
        w.out.push_back(make(OpStore, {dp, value, kAligned, 4}));
        const uint32_t past = w.add(OpUGreaterThanEqual, b.boolean, {x, c_cap});
        const uint32_t over = w.add(OpLogicalAnd, b.boolean, {ours, past});
        const uint32_t back = w.add(OpISub, b.u32, {x, c_4095});
        const uint32_t back64 = w.add(OpUConvert, b.u64, {back});
        const uint32_t back4 = w.add(OpShiftLeftLogical, b.u64, {back64, l_2});
        const uint32_t last = w.add(OpISub, b.u64, {addr, back4});
        call[4] = w.add(OpSelect, b.u64, {over, last, addr});
        inserts.push_back({calls[c], std::move(w.out)});
    }

    Ins& st = m.ins[at_struct];
    st.push_back(b.u64);
    st[0] = OpTypeStruct | (uint32_t)st.size() << 16;
    size_t last_decoration = 0;
    for (size_t i = 0; i < b.globals_end; i++)
        if (op(m.ins[i]) == OpDecorate || op(m.ins[i]) == OpMemberDecorate) last_decoration = i;
    if (!last_decoration) return "no decorations";
    inserts.push_back({b.globals_end, std::move(b.new_globals)});
    inserts.push_back({last_decoration + 1, {make(OpMemberDecorate, {pc_struct, member, kOffset, kPushOffset})}});

    std::vector<Ins> out;
    out.reserve(m.ins.size() + 256);
    std::sort(inserts.begin(), inserts.end(), [](const auto& a, const auto& c) { return a.first < c.first; });
    size_t next = 0;
    for (size_t i = 0; i <= m.ins.size(); i++) {
        for (; next < inserts.size() && inserts[next].first == i; next++)
            for (Ins& x : inserts[next].second) out.push_back(std::move(x));
        if (i < m.ins.size()) out.push_back(std::move(m.ins[i]));
    }
    m.ins = std::move(out);
    spv = write(m);
    return "list made larger: " + std::to_string(ges.size()) + " compares, " + std::to_string(mins.size()) + " counts, " +
           std::to_string(calls.size()) + " writes";
}

/// The moss task stage: its guard `work group > 4095` becomes kBig - 1
inline std::string patch_task(std::vector<uint32_t>& spv) {
    using namespace detail;
    Module m;
    if (!parse(spv, m)) return "not SPIR-V";
    Builder b(m);
    if (!b.u32 || !b.globals_end) return "types not found";
    std::vector<size_t> at;
    for (size_t i = b.globals_end; i < m.ins.size(); i++)
        if (op(m.ins[i]) == OpUGreaterThan && b.is_c32(m.ins[i][4], kGameCap - 1)) at.push_back(i);
    if (at.size() != 1) return "guards: " + std::to_string(at.size());
    m.ins[at[0]][4] = b.c32(kBig - 1);
    std::vector<Ins> out;
    out.reserve(m.ins.size() + 1);
    for (size_t i = 0; i < m.ins.size(); i++) {
        if (i == b.globals_end)
            for (Ins& x : b.new_globals) out.push_back(std::move(x));
        out.push_back(std::move(m.ins[i]));
    }
    m.ins = std::move(out);
    spv = write(m);
    return "guard made larger";
}

/// A turf blade program: its guard `cell > 4095` becomes kBig - 1; each read of a cell list entry comes from the buffer's
/// region for that list (words 2, 3) when the list is one the renderer has seen, else from the game's list as before
inline std::string patch_blade(std::vector<uint32_t>& spv) {
    using namespace detail;
    Module m;
    if (!parse(spv, m)) return "not SPIR-V";
    Builder b(m);
    if (!b.u32 || !b.u64 || !b.boolean || !b.globals_end) return "types not found";
    std::vector<size_t> guards;
    for (size_t i = b.globals_end; i < m.ins.size(); i++)
        if (op(m.ins[i]) == OpUGreaterThan && b.is_c32(m.ins[i][4], kGameCap - 1)) guards.push_back(i);
    if (guards.size() != 1) return "guards: " + std::to_string(guards.size());
    const uint32_t cell = m.ins[guards[0]][3];
    // the entry's word index: ((list + ((cell << 2) + 64)) - base) >> 2
    uint32_t entry = 0, list_lo = 0;
    for (size_t i = b.globals_end; i < m.ins.size(); i++) {
        const Ins& d = m.ins[i];
        if (op(d) != OpShiftRightLogical || !b.is_c32(d[4], 2)) continue;
        const Ins* sub = b.def(d[3]);
        if (!sub || op(*sub) != OpISub) continue;
        const Ins* add = b.def((*sub)[3]);
        if (!add || op(*add) != OpIAdd) continue;
        for (int s = 0; s < 2; s++) {
            const Ins* inner = b.def((*add)[3 + s]);
            if (!inner || op(*inner) != OpIAdd) continue;
            const uint32_t sh = b.is_c32((*inner)[4], 64) ? (*inner)[3] : b.is_c32((*inner)[3], 64) ? (*inner)[4] : 0;
            const Ins* shl = sh ? b.def(sh) : nullptr;
            if (!shl || op(*shl) != OpShiftLeftLogical || (*shl)[3] != cell || !b.is_c32((*shl)[4], 2)) continue;
            if (entry && entry != d[2]) return "two entry indexes";
            entry = d[2], list_lo = (*add)[3 + (1 - s)];
        }
    }
    if (!entry) return "no entry index";
    std::vector<size_t> loads;
    std::vector<uint32_t> chains;
    for (const Ins& x : m.ins)
        if (op(x) == OpAccessChain && x.back() == entry) chains.push_back(x[2]);
    for (size_t i = b.globals_end; i < m.ins.size(); i++)
        if (op(m.ins[i]) == OpLoad && m.ins[i][1] == b.u32 && std::find(chains.begin(), chains.end(), m.ins[i][3]) != chains.end())
            loads.push_back(i);
    if (loads.empty()) return "no entry loads";
    uint32_t pc_var = 0, pc_struct = 0;
    for (size_t i = 0; i < b.globals_end; i++)
        if (op(m.ins[i]) == OpVariable && m.ins[i][3] == kPushConstant) {
            pc_var = m.ins[i][2];
            const Ins* p = b.def(m.ins[i][1]);
            if (p) pc_struct = (*p)[3];
        }
    size_t at_struct = 0;
    for (size_t i = 0; i < b.globals_end; i++)
        if (op(m.ins[i]) == OpTypeStruct && m.ins[i][1] == pc_struct) at_struct = i;
    if (!pc_var || !at_struct) return "no push constants";
    const uint32_t member = (uint32_t)m.ins[at_struct].size() - 2;

    // the camera's height over the blade, squared in the camera distance, becomes 0: c3 word 17 is the camera's y
    std::vector<size_t> heights;
    for (size_t i = b.globals_end; i < m.ins.size(); i++) {
        const Ins& f = m.ins[i];
        if (op(f) != OpExtInst || f.size() != 8 || f[4] != kFma) continue;
        const Ins* mul = b.def(f[7]);
        if (!mul || op(*mul) != OpFMul || (*mul)[3] != (*mul)[4]) continue;
        const Ins* add = b.def((*mul)[3]);
        if (!add || op(*add) != OpFAdd) continue;
        for (int s = 0; s < 2; s++) {
            const Ins* load = b.def((*add)[3 + s]);
            const Ins* chain = load && op(*load) == OpLoad ? b.def((*load)[3]) : nullptr;
            if (chain && op(*chain) == OpAccessChain && b.is_c32(chain->back(), 17)) { heights.push_back(i); break; }
        }
    }
    if (heights.size() != 1) return "camera heights: " + std::to_string(heights.size());
    const uint32_t inner = m.ins[heights[0]][2];
    Ins& height = m.ins[b.defs[m.ins[heights[0]][7]]];
    height[0] = OpFSub | (uint32_t)height.size() << 16;
    size_t outer = 0;
    for (size_t i = b.globals_end; i < m.ins.size(); i++)
        if (op(m.ins[i]) == OpExtInst && m.ins[i].size() == 8 && m.ins[i][4] == kFma && m.ins[i][7] == inner) outer = outer ? SIZE_MAX : i;
    if (!outer || outer == SIZE_MAX) return "no single camera distance";
    uint32_t f32 = 0;
    for (size_t i = 0; i < b.globals_end; i++)
        if (op(m.ins[i]) == OpTypeFloat && m.ins[i][2] == 32) f32 = m.ins[i][1];
    if (!f32) return "no float type";
    const float scale = 1.0f / (kTurfReach * kTurfReach);
    uint32_t scale_bits;
    std::memcpy(&scale_bits, &scale, 4);
    const uint32_t c_scale = b.global(make(OpConstant, {f32, b.id(), scale_bits}));
    const uint32_t distance = m.ins[outer][2], game_distance = b.id();
    m.ins[outer][2] = game_distance;

    m.ins[guards[0]][4] = b.c32(kBig - 1);
    const uint32_t c_member = b.c32(member), c_mask = b.c32(kBig - 1);
    const uint32_t l_0 = b.c64(0), l_2 = b.c64(2), l_16 = b.c64(16), l_24 = b.c64(24), l_64 = b.c64(64), l_trash = b.c64(kTrash),
                   l_region2 = b.c64(kRegion[2]), l_region3 = b.c64(kRegion[3]);
    const uint32_t p_pc = b.ptr(kPushConstant, b.u64), p_u64 = b.ptr(kPhysical, b.u64), p_u32 = b.ptr(kPhysical, b.u32);

    Code k{b};
    const uint32_t pc = k.add(OpAccessChain, p_pc, {pc_var, c_member});
    const uint32_t P = k.add(OpLoad, b.u64, {pc});
    const uint32_t t2_at = k.add(OpIAdd, b.u64, {P, l_16});
    const uint32_t t2_ptr = k.add(OpConvertUToPtr, p_u64, {t2_at});
    const uint32_t t2 = k.add(OpLoad, b.u64, {t2_ptr, kAligned, 8});
    const uint32_t t3_at = k.add(OpIAdd, b.u64, {P, l_24});
    const uint32_t t3_ptr = k.add(OpConvertUToPtr, p_u64, {t3_at});
    const uint32_t t3 = k.add(OpLoad, b.u64, {t3_ptr, kAligned, 8});
    const uint32_t t2_lo = k.add(OpUConvert, b.u32, {t2});
    const uint32_t t3_lo = k.add(OpUConvert, b.u32, {t3});
    const uint32_t t2_live = k.add(OpINotEqual, b.boolean, {t2, l_0});
    const uint32_t t3_live = k.add(OpINotEqual, b.boolean, {t3, l_0});
    const uint32_t e2 = k.add(OpIEqual, b.boolean, {list_lo, t2_lo});
    const uint32_t e3 = k.add(OpIEqual, b.boolean, {list_lo, t3_lo});
    const uint32_t m2 = k.add(OpLogicalAnd, b.boolean, {e2, t2_live});
    const uint32_t m3 = k.add(OpLogicalAnd, b.boolean, {e3, t3_live});
    const uint32_t seen = k.add(OpLogicalOr, b.boolean, {m2, m3});
    const uint32_t region = k.add(OpSelect, b.u64, {m2, l_region2, l_region3});
    const uint32_t ix = k.add(OpBitwiseAnd, b.u32, {cell, c_mask});
    const uint32_t ix64 = k.add(OpUConvert, b.u64, {ix});
    const uint32_t ix4 = k.add(OpShiftLeftLogical, b.u64, {ix64, l_2});
    const uint32_t a1 = k.add(OpIAdd, b.u64, {P, region});
    const uint32_t a2 = k.add(OpIAdd, b.u64, {a1, l_64});
    const uint32_t a3 = k.add(OpIAdd, b.u64, {a2, ix4});
    const uint32_t trash = k.add(OpIAdd, b.u64, {P, l_trash});
    const uint32_t a4 = k.add(OpSelect, b.u64, {seen, a3, trash});
    const uint32_t vp = k.add(OpConvertUToPtr, p_u32, {a4});
    const uint32_t v = k.add(OpLoad, b.u32, {vp, kAligned, 4});

    std::vector<std::pair<size_t, std::vector<Ins>>> inserts;
    inserts.push_back({b.defs[entry] + 1, std::move(k.out)});
    inserts.push_back({outer + 1, {make(OpFMul, {f32, distance, game_distance, c_scale})}});
    for (size_t i : loads) {
        Ins& x = m.ins[i];
        const uint32_t result = x[2], game = b.id();
        x[2] = game;
        inserts.push_back({i + 1, {make(OpSelect, {b.u32, result, seen, v, game})}});
    }
    Ins& st = m.ins[at_struct];
    st.push_back(b.u64);
    st[0] = OpTypeStruct | (uint32_t)st.size() << 16;
    size_t last_decoration = 0;
    for (size_t i = 0; i < b.globals_end; i++)
        if (op(m.ins[i]) == OpDecorate || op(m.ins[i]) == OpMemberDecorate) last_decoration = i;
    if (!last_decoration) return "no decorations";
    inserts.push_back({b.globals_end, std::move(b.new_globals)});
    inserts.push_back({last_decoration + 1, {make(OpMemberDecorate, {pc_struct, member, kOffset, kPushOffset})}});

    std::vector<Ins> out;
    out.reserve(m.ins.size() + 64);
    std::stable_sort(inserts.begin(), inserts.end(), [](const auto& a, const auto& c) { return a.first < c.first; });
    size_t next = 0;
    for (size_t i = 0; i <= m.ins.size(); i++) {
        for (; next < inserts.size() && inserts[next].first == i; next++)
            for (Ins& x : inserts[next].second) out.push_back(std::move(x));
        if (i < m.ins.size()) out.push_back(std::move(m.ins[i]));
    }
    m.ins = std::move(out);
    spv = write(m);
    return "list made larger: " + std::to_string(loads.size()) + " entry reads; camera height left out of the blade count, reach x" + std::to_string((int)kTurfReach);
}

}  // namespace survivors_moss_list

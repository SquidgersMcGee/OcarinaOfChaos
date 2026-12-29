// Synthetic native instructions built from encoding fields, not copied from a game program.
// Check the effective FFMA operands after interpreting the fallback lowering's REGMAP prefixes, and the first lowering's
// register copies (register_pressure.h).
//   python -I -B tests/test_lower_register_markers.py
#include <array>
#include <cstdio>
#include <vector>
#include "lower_ampere.h"

using Shader::Ampere::Instruction;

namespace {
constexpr Instruction kExit{{0x794d, 0, 0x03800000, 0}};

Instruction fma(u32 dst, u32 a, u32 b, u32 c) {
    // @PT FFMA.FTZ Rd, Ra, Rb, Rc; register source form, round-to-nearest.
    return Instruction{{0x7223U | (dst << 16) | (a << 24), b, c | 0x10000U, 0}};
}

// The first lowering borrows low registers for the native high ones (bank 1), their own values kept in bank 2.
bool check_copies(u32 dst, u32 a, u32 b, u32 c) {
    const std::vector<Instruction> code{Instruction{{0x7c02U, 5, 0x08000f00U, 0}}, fma(dst, a, b, c), kExit};
    const auto lowered = Shader::Ampere::LowerToMaxwell(code);
    if (!lowered) {
        std::fprintf(stderr, "register copies: lowering failed: %.*s\n", int(lowered.error.size()), lowered.error.data());
        return false;
    }
    constexpr u32 product = 0x10000;
    std::array<std::array<u32, 256>, 3> held{};
    for (u32 bank = 0; bank < 3; ++bank)
        for (u32 r = 0; r < 256; ++r) held[bank][r] = bank * 256 + r;
    auto want = held;
    want[dst >= 216 ? 1 : 0][dst] = product;
    u32 found = 0;
    for (u32 i = lowered.source_instruction_offsets[1]; i < lowered.source_instruction_offsets[2]; ++i) {
        const u64 w = lowered.instructions[i];
        const u32 to = w & 0xff, to_bank = (w >> 8) & 3, from_bank = (w >> 10) & 3, from = (w >> 20) & 0xff;
        if ((w & 0xff80000000000000ULL) == 0x5980000000000000ULL) {
            const auto native = [](u32 r) { return r >= 216 ? 256 + r : r; };
            if (held[0][(w >> 8) & 0xff] != native(a) || held[0][(w >> 20) & 0xff] != native(b) ||
                held[0][(w >> 39) & 0xff] != native(c)) {
                std::fprintf(stderr, "register copies: FFMA %u,%u,%u,%u reads other registers\n", dst, a, b, c);
                return false;
            }
            held[0][to] = product;
            ++found;
        } else if (to_bank < 3 && from_bank < 3 && w == Shader::Ampere::NativeRegisterCopy(to_bank, to, from_bank, from)) {
            held[to_bank][to] = held[from_bank][from];
        } else {
            std::fprintf(stderr, "register copies: unexpected word %016llx\n", static_cast<unsigned long long>(w));
            return false;
        }
    }
    want[2] = held[2];
    if (found != 1 || held != want) {
        std::fprintf(stderr, "register copies: FFMA %u,%u,%u,%u leaves other registers changed\n", dst, a, b, c);
        return false;
    }
    return true;
}

bool check(u32 dst, u32 a, u32 b, u32 c, bool uniform) {
    std::vector<Instruction> code;
    // Referencing UR5 reserves the emulated uniform bank, so native GPRs >=216 are extended.
    // Without a uniform reference, GPRs 216..245 are ordinary GPRs and still cannot be markers.
    if (uniform) code.push_back(Instruction{{0x7c02U, 5, 0x08000f00U, 0}}); // MOV R0, UR5
    code.push_back(fma(dst, a, b, c));
    code.push_back(kExit);
    const auto lowered = lower_fallback(code);
    if (!lowered) {
        std::fprintf(stderr, "register markers: lowering failed: %.*s\n",
                     int(lowered.error.size()), lowered.error.data());
        return false;
    }
    std::array<u32, 256> mapping{};
    for (u64 word : lowered.instructions) {
        if ((word >> 51) == (0xefe0ULL >> 3)) {
            const u32 runs = (word >> 40) & 3;
            for (u32 i = 0; i < runs && i < 2; ++i) {
                const u32 number = (word >> (i ? 20 : 0)) & 0xff;
                const u32 target = (word >> (i ? 28 : 8)) & 0xff;
                const u32 length = ((word >> (36 + 2 * i)) & 3) + 1;
                for (u32 k = 0; k < length; ++k) mapping[number + k] = 256 + target + k;
            }
            continue;
        }
        if ((word & 0xff80000000000000ULL) == 0x5980000000000000ULL) {
            const auto reg = [&](u32 shift) {
                const u32 number = (word >> shift) & 0xff;
                return mapping[number] ? mapping[number] : number;
            };
            const auto expected = [&](u32 native) {
                return native >= (uniform ? 216U : 246U) ? native + 256 : native;
            };
            const std::array<u32, 4> got{reg(0), reg(8), reg(20), reg(39)};
            const std::array<u32, 4> want{expected(dst), expected(a), expected(b), expected(c)};
            if (got != want) {
                std::fprintf(stderr,
                    "register markers: FFMA %u,%u,%u,%u (uniform=%d) became %u,%u,%u,%u; expected %u,%u,%u,%u\n",
                    dst, a, b, c, int(uniform), got[0], got[1], got[2], got[3], want[0], want[1], want[2], want[3]);
                return false;
            }
            return true;
        }
        mapping.fill(0); // Prefixes apply to the next non-prefix instruction only.
    }
    std::fprintf(stderr, "register markers: missing FFMA\n");
    return false;
}
} // namespace

int main() {
    u32 cases = 0, failures = 0;
    for (u32 source = 216; source < 238; ++source) {
        for (bool uniform : {false, true}) {
            const u32 dst = uniform ? 238 : 248;
            failures += !check(dst, 17, source, dst, uniform);
            ++cases;
            failures += !check(dst, source, 17, dst, uniform);
            ++cases;
        }
        failures += !check_copies(238, 17, source, 238);
        failures += !check_copies(238, source, 17, 238);
        failures += !check_copies(213, 210, source, 238);
        cases += 3;
    }
    // Two occupied marker-bank blocks, with a repeated destination/addend that must remain shared.
    failures += !check(248, 220, 216, 248, false);
    ++cases;
    std::printf("register markers: %u cases, %u failures\n", cases, failures);
    return failures ? 1 : 0;
}

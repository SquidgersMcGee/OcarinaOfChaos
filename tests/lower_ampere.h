// The lowering of a native program as vk_shader.cpp's parse_code does it: lower_to_maxwell.h, then lower_to_maxwell_regmap.h
#pragma once
#include <span>
#include <vector>
#include "shader_recompiler/frontend/ampere/lower_to_maxwell.h"
#include "shader_recompiler/frontend/ampere/lower_to_maxwell_regmap.h"

inline Shader::AmpereRegmap::LoweredProgram lower_fallback(std::span<const Shader::Ampere::Instruction> code) {
    static_assert(sizeof(Shader::AmpereRegmap::Instruction) == sizeof(Shader::Ampere::Instruction));
    return Shader::AmpereRegmap::LowerToMaxwell(
        std::span{reinterpret_cast<const Shader::AmpereRegmap::Instruction*>(code.data()), code.size()});
}

inline Shader::Ampere::LoweredProgram lower_product(std::span<const Shader::Ampere::Instruction> code) {
    auto lowered = Shader::Ampere::LowerToMaxwell(code);
    if (lowered) return lowered;
    const auto old = lower_fallback(code);
    if (!old) return lowered;
    lowered = {};
    lowered.instructions = old.instructions;
    lowered.source_instruction_offsets = old.source_instruction_offsets;
    lowered.source_size = old.source_size;
    lowered.required_texture_buffer = old.required_texture_buffer;
    lowered.high_uniform_registers = old.high_uniform_registers;
    return lowered;
}

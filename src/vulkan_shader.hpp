#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct ShaderSource;

namespace vk {

enum class ShaderStage { vertex, fragment };

struct ShaderProgram {
    std::vector<std::uint32_t> vertex;
    std::vector<std::uint32_t> fragment;
    explicit operator bool() const { return !vertex.empty() && !fragment.empty(); }
};

std::vector<std::uint32_t> compileShader(ShaderStage stage, const ShaderSource& source,
                                         std::string& log);

ShaderProgram compileProgram(const ShaderSource& vertex, const ShaderSource& fragment, std::string& log);

}

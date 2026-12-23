#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct ShaderSource;

namespace vk {

enum class ShaderStage { vertex, fragment };

std::vector<std::uint32_t> compileShader(ShaderStage stage, const ShaderSource& source,
                                         std::string& log);

}

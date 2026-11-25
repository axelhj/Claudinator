// GLSL source preprocessing: expands `#include "file"` lines. Pure, unit-tested.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

struct ShaderSource {
    std::string text;
    // files[i] is the file GLSL reports as source string i in compile errors
    // (e.g. "0(12)" on NVIDIA = files[0], line 12).
    std::vector<std::string> files;
};

// Loads a file by name (relative to the shader directory); nullopt if missing.
using ShaderLoader = std::function<std::optional<std::string>(const std::string&)>;

// Expands includes recursively, inserting #line directives so error line numbers
// point at the original files. On failure returns nullopt and fills `error`.
std::optional<ShaderSource> expandIncludes(const std::string& name, const ShaderLoader& load,
                                           std::string& error);

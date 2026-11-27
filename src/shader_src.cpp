#include "shader_src.hpp"

#include <sstream>

namespace {

constexpr int kMaxDepth = 8;  // also catches include cycles

// If `line` is `#include "name"` (leading spaces allowed), stores name and returns true.
bool parseInclude(const std::string& line, std::string& name) {
    const size_t start = line.find_first_not_of(" \t");
    if (start == std::string::npos || line.compare(start, 8, "#include") != 0) return false;
    const size_t open = line.find('"', start + 8);
    const size_t close = open == std::string::npos ? open : line.find('"', open + 1);
    if (close == std::string::npos) return false;
    name = line.substr(open + 1, close - open - 1);
    return true;
}

bool expand(const std::string& name, const ShaderLoader& load, int depth, ShaderSource& out,
            std::string& error) {
    if (depth > kMaxDepth) {
        error = "include depth > " + std::to_string(kMaxDepth) + " (cycle?) at " + name;
        return false;
    }
    const std::optional<std::string> text = load(name);
    if (!text) {
        error = "cannot read shader file " + name;
        return false;
    }
    const size_t fileIndex = out.files.size();
    out.files.push_back(name);
    if (depth > 0) out.text += "#line 1 " + std::to_string(fileIndex) + "\n";

    std::istringstream in(*text);
    std::string line, include;
    for (int lineNo = 1; std::getline(in, line); ++lineNo) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        // An included file's #version is the includer's already (a shader can include another
        // whole shader to make a variant of it).
        if (depth > 0 && line.rfind("#version", 0) == 0) line.clear();
        if (!parseInclude(line, include)) {
            out.text += line;
            out.text += '\n';
            continue;
        }
        if (!expand(include, load, depth + 1, out, error)) return false;
        out.text += "#line " + std::to_string(lineNo + 1) + " " + std::to_string(fileIndex) + "\n";
    }
    return true;
}

}  // namespace

std::optional<ShaderSource> expandIncludes(const std::string& name, const ShaderLoader& load,
                                           std::string& error) {
    ShaderSource out;
    if (!expand(name, load, 0, out, error)) return std::nullopt;
    return out;
}

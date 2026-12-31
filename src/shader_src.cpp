#include "shader_src.hpp"

#include <sstream>

namespace {

constexpr int kMaxDepth = 8;

// Replace block comments with whitespace so a directive following a closing
// delimiter can be spliced out without leaving a dangling opening delimiter.
void stripComments(std::string& line, bool& block) {
    for (size_t i = 0; i < line.size();) {
        if (block) {
            const size_t close = line.find("*/", i);
            block = close == std::string::npos;
            const size_t end = block ? line.size() : close + 2;
            line.replace(i, end-i, end-i, ' ');
            i = end;
        } else if (line.compare(i, 2, "//") == 0) {
            return;
        } else if (line.compare(i, 2, "/*") == 0) {
            line[i] = line[i+1] = ' ';
            i += 2;
            block = true;
        } else if (line[i] == '"') {
            i = line.find('"', i+1);
            if (i == std::string::npos) return;
            ++i;
        } else ++i;
    }
}

bool parseInclude(const std::string& line, std::string& name) {
    const size_t hash = line.find_first_not_of(" \t");
    if (hash == std::string::npos || line[hash] != '#') return false;
    const size_t start = line.find_first_not_of(" \t", hash+1);
    if (start == std::string::npos || line.compare(start, 7, "include") != 0) return false;
    const size_t open = line.find_first_not_of(" \t", start + 7);
    if (open == std::string::npos || line[open] != '"') return false;
    const size_t close = line.find('"', open + 1);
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
    bool block = false;
    for (int lineNo = 1; std::getline(in, line); ++lineNo) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        stripComments(line, block);
        const auto start = line.find_first_not_of(" \t");
        if (depth > 0 && start != std::string::npos && line.compare(start, 8, "#version") == 0) line.clear();
        if (!parseInclude(line, include)) {
            out.text += line;
            out.text += '\n';
            continue;
        }
        if (!expand(include, load, depth + 1, out, error)) return false;
        out.text += "#line " + std::to_string(lineNo + 1) + " " + std::to_string(fileIndex) + "\n";
    }
    if (block) {
        error = "unterminated block comment in " + name;
        return false;
    }
    return true;
}

}              

std::optional<ShaderSource> expandIncludes(const std::string& name, const ShaderLoader& load,
                                           std::string& error) {
    ShaderSource out;
    if (!expand(name, load, 0, out, error)) return std::nullopt;
    return out;
}

#include "gl.hpp"

#include "shader_src.hpp"

#include <stb_image_write.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

namespace gl {
namespace {

const char* typeName(GLenum type) {
    switch (type) {
        case GL_DEBUG_TYPE_ERROR: return "error";
        case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: return "deprecated";
        case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR: return "undefined behaviour";
        case GL_DEBUG_TYPE_PORTABILITY: return "portability";
        case GL_DEBUG_TYPE_PERFORMANCE: return "performance";
        default: return "other";
    }
}

void GLAPIENTRY onDebugMessage(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei,
                               const GLchar* message, const void*) {
    if (source == GL_DEBUG_SOURCE_SHADER_COMPILER) return;  // compileProgram reports these
    const bool fatal = type == GL_DEBUG_TYPE_ERROR || type == GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR ||
                       severity == GL_DEBUG_SEVERITY_HIGH;
    std::fprintf(stderr, "[GL %s #%u] %s\n", typeName(type), id, message);
    if (fatal) {
        std::fflush(stderr);
        std::abort();
    }
}

std::optional<std::string> readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return std::nullopt;
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// Compiles one stage; returns 0 and appends to `log` on failure.
GLuint compileStage(GLenum stage, const std::string& dir, const std::string& file,
                    std::string& log) {
    std::string error;
    const auto src = expandIncludes(
        file, [&](const std::string& name) { return readFile(dir + "/" + name); }, error);
    if (!src) {
        log += error + "\n";
        return 0;
    }
    const GLuint shader = glCreateShader(stage);
    const char* text = src->text.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok) return shader;

    char buf[4096];
    glGetShaderInfoLog(shader, sizeof buf, nullptr, buf);
    log += file + " failed to compile";
    for (size_t i = 0; i < src->files.size(); ++i)
        log += (i ? ", " : "  [source ") + std::to_string(i) + "=" + src->files[i];
    log += "]\n" + std::string(buf);
    glDeleteShader(shader);
    return 0;
}

}  // namespace

void installDebugCallback() {
    GLint flags = 0;
    glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
    if (!(flags & GL_CONTEXT_FLAG_DEBUG_BIT)) return;

    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);  // callback runs inside the offending call
    glDebugMessageCallback(onDebugMessage, nullptr);
    // Drivers (NVIDIA especially) chat about buffer placement; keep only real issues.
    glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, nullptr,
                          GL_FALSE);
    // Known-harmless NVIDIA performance notes: 131218 = shader recompiled for GL state,
    // 131154 = glReadPixels syncs with rendering (only --shot does that).
    const GLuint mutedPerf[] = {131218, 131154};
    glDebugMessageControl(GL_DEBUG_SOURCE_API, GL_DEBUG_TYPE_PERFORMANCE, GL_DONT_CARE, 2,
                          mutedPerf, GL_FALSE);
}

const char* rendererName() { return reinterpret_cast<const char*>(glGetString(GL_RENDERER)); }

Program compileProgram(const std::string& dir, const std::string& vertFile,
                       const std::string& fragFile, std::string& log) {
    const GLuint vs = compileStage(GL_VERTEX_SHADER, dir, vertFile, log);
    const GLuint fs = compileStage(GL_FRAGMENT_SHADER, dir, fragFile, log);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return {};
    }
    Program program(glCreateProgram());
    glAttachShader(program.get(), vs);
    glAttachShader(program.get(), fs);
    glLinkProgram(program.get());
    glDeleteShader(vs);  // flagged for deletion; freed with the program
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(program.get(), GL_LINK_STATUS, &ok);
    if (!ok) {
        char buf[4096];
        glGetProgramInfoLog(program.get(), sizeof buf, nullptr, buf);
        log += vertFile + " + " + fragFile + " failed to link\n" + buf;
        return {};
    }
    return program;
}

std::vector<unsigned char> readScreenshot(int width, int height) {
    const std::ptrdiff_t stride = std::ptrdiff_t(width) * 3;
    std::vector<unsigned char> pixels(std::size_t(stride) * height);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    for (int row = 0; row < height / 2; ++row) {
        auto first = pixels.begin() + row * stride;
        std::swap_ranges(first, first + stride, pixels.begin() + (height - 1 - row) * stride);
    }
    return pixels;
}

bool saveScreenshot(const std::string& path, int width, int height) {
    const auto pixels = readScreenshot(width, height);
    return writePng(path, width, height, pixels.data());
}

bool writePng(const std::string& path, int width, int height, const unsigned char* rgb) {
    return stbi_write_png(path.c_str(), width, height, 3, rgb, width * 3) != 0;
}

}  // namespace gl

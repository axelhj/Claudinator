// Small OpenGL helpers shared by the app: RAII handles, debug output, shaders, screenshots.
#pragma once

#include <glad/gl.h>

#include <string>
#include <utility>
#include <vector>

namespace gl {

// Move-only owner of one GL object name; deletes it when destroyed.
enum class Kind { Buffer, VertexArray, Program, Texture, Framebuffer };

template <Kind K>
class Handle {
public:
    Handle() = default;
    explicit Handle(GLuint id) : id_(id) {}
    ~Handle() { reset(); }
    Handle(Handle&& o) noexcept : id_(std::exchange(o.id_, 0)) {}
    Handle& operator=(Handle&& o) noexcept {
        if (this != &o) {
            reset();
            id_ = std::exchange(o.id_, 0);
        }
        return *this;
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;

    GLuint get() const { return id_; }
    explicit operator bool() const { return id_ != 0; }

    void reset() {
        if (id_ == 0) return;
        if constexpr (K == Kind::Buffer) glDeleteBuffers(1, &id_);
        if constexpr (K == Kind::VertexArray) glDeleteVertexArrays(1, &id_);
        if constexpr (K == Kind::Program) glDeleteProgram(id_);
        if constexpr (K == Kind::Texture) glDeleteTextures(1, &id_);
        if constexpr (K == Kind::Framebuffer) glDeleteFramebuffers(1, &id_);
        id_ = 0;
    }

private:
    GLuint id_ = 0;
};

using Buffer = Handle<Kind::Buffer>;
using VertexArray = Handle<Kind::VertexArray>;
using Program = Handle<Kind::Program>;
using Texture = Handle<Kind::Texture>;
using Framebuffer = Handle<Kind::Framebuffer>;

// Routes GL debug messages to stderr. Errors and high-severity messages abort,
// so a bad GL call fails at the call site (run under a debugger to see the stack).
// Shader compiler messages never abort: compile errors are reported by compileProgram.
// Needs a context created with the debug flag; does nothing otherwise.
void installDebugCallback();

// GL_RENDERER string, e.g. "NVIDIA GeForce GTX 1650 ...".
const char* rendererName();

// Compiles and links a vertex + fragment program from shader files in `dir`
// (with #include support). Returns an empty Program and fills `log` on failure.
Program compileProgram(const std::string& dir, const std::string& vertFile,
                       const std::string& fragFile, std::string& log);

// Reads the current back buffer (width x height pixels) and writes it as a PNG.
std::vector<unsigned char> readScreenshot(int width, int height);
bool saveScreenshot(const std::string& path, int width, int height);
// Writes tightly packed RGB rows (row 0 = top) as a PNG; no GL needed.
bool writePng(const std::string& path, int width, int height, const unsigned char* rgb);

}  // namespace gl

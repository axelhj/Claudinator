#include "gl.hpp"

#include <glad/gl.h>

#include <cstdio>
#include <cstdlib>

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

void GLAPIENTRY onDebugMessage(GLenum, GLenum type, GLuint id, GLenum severity, GLsizei,
                               const GLchar* message, const void*) {
    const bool fatal = type == GL_DEBUG_TYPE_ERROR || type == GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR ||
                       severity == GL_DEBUG_SEVERITY_HIGH;
    std::fprintf(stderr, "[GL %s #%u] %s\n", typeName(type), id, message);
    if (fatal) {
        std::fflush(stderr);
        std::abort();
    }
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
}

const char* rendererName() { return reinterpret_cast<const char*>(glGetString(GL_RENDERER)); }

}  // namespace gl

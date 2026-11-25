// Small OpenGL helpers shared by the app.
#pragma once

namespace gl {

// Routes GL debug messages to stderr. Errors and high-severity messages abort,
// so a bad GL call fails at the call site (run under a debugger to see the stack).
// Needs a context created with the debug flag; does nothing otherwise.
void installDebugCallback();

// GL_RENDERER string, e.g. "NVIDIA GeForce GTX 1650 ...".
const char* rendererName();

}  // namespace gl

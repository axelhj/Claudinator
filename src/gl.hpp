                                                                                            
#pragma once

#include <glad/gl.h>

#include <string>
#include <utility>
#include <vector>

namespace gl {

                                                                    
enum class Kind { Buffer, VertexArray, Program, Texture, Framebuffer, Query };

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
        if constexpr (K == Kind::Query) glDeleteQueries(1, &id_);
        id_ = 0;
    }

private:
    GLuint id_ = 0;
};

using Buffer = Handle<Kind::Buffer>;
using VertexArray = Handle<Kind::VertexArray>;
using Program = Handle<Kind::Program>;
using Texture = Handle<Kind::Texture>;
using Query = Handle<Kind::Query>;
using Framebuffer = Handle<Kind::Framebuffer>;

                                                                               
                                                                                   
                                                                                       
                                                                       
void installDebugCallback();

                                                          
const char* rendererName();

                                                                            
                                                                                
Program compileProgram(const std::string& dir, const std::string& vertFile,
                       const std::string& fragFile, std::string& log);

                                                                                
std::vector<unsigned char> readScreenshot(int width, int height);
bool saveScreenshot(const std::string& path, int width, int height);
                                                                       
bool writePng(const std::string& path, int width, int height, const unsigned char* rgb);

}                 

#include "renderer.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec3 color;     // linear RGB base colour
    glm::vec2 material;  // x roughness, y metallic
};

struct Material {
    glm::vec3 color;
    float roughness;
    float metallic;
};

Vertex vert(glm::vec3 p, glm::vec3 n, const Material& m) {
    return {p, n, m.color, {m.roughness, m.metallic}};
}

// One quad centred at c spanning ±u, ±v. Counter-clockwise seen from n = u×v.
void addQuad(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 u, glm::vec3 v, const Material& m) {
    const glm::vec3 n = glm::normalize(glm::cross(u, v));
    const glm::vec3 p[4] = {c - u - v, c + u - v, c + u + v, c - u + v};
    for (int i : {0, 1, 2, 0, 2, 3}) out.push_back(vert(p[i], n, m));
}

// Axis-aligned box from its centre and half extents.
void addBox(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 h, const Material& m) {
    const glm::vec3 x{h.x, 0, 0}, y{0, h.y, 0}, z{0, 0, h.z};
    addQuad(out, c + x, -z, y, m);  // +X
    addQuad(out, c - x, z, y, m);   // -X
    addQuad(out, c + y, z, x, m);   // +Y
    addQuad(out, c - y, x, z, m);   // -Y
    addQuad(out, c + z, x, y, m);   // +Z
    addQuad(out, c - z, -x, y, m);  // -Z
}

// UV sphere with smooth normals.
void addSphere(std::vector<Vertex>& out, glm::vec3 c, float r, const Material& m) {
    constexpr int kSlices = 32, kStacks = 16;
    auto point = [](int slice, int stack) {
        const float theta = float(stack) / kStacks * 3.14159265f;  // from +Y down
        const float phi = float(slice) / kSlices * 6.28318531f;
        return glm::vec3(std::sin(theta) * std::cos(phi), std::cos(theta),
                         -std::sin(theta) * std::sin(phi));
    };
    for (int st = 0; st < kStacks; ++st) {
        for (int sl = 0; sl < kSlices; ++sl) {
            const glm::vec3 q[4] = {point(sl, st), point(sl, st + 1), point(sl + 1, st + 1),
                                    point(sl + 1, st)};
            for (int i : {0, 1, 2, 0, 2, 3}) out.push_back(vert(c + r * q[i], q[i], m));
        }
    }
}

std::vector<Vertex> buildTestScene() {
    std::vector<Vertex> v;
    // Ground reaches past the 5 km far plane so the horizon is fog, not an edge.
    addQuad(v, {0, 0, 0}, {0, 0, 6000}, {6000, 0, 0}, {{0.13f, 0.20f, 0.07f}, 0.9f, 0});
    addBox(v, {0, 4, 0}, {4, 4, 4}, {{0.60f, 0.22f, 0.12f}, 0.7f, 0});  // one 8 m tile
    addBox(v, {10, 1, 6}, {1, 1, 1}, {{0.70f, 0.70f, 0.68f}, 0.5f, 0});  // 2 m scale ref

    // Material test row: dielectric (front) and metal (back), roughness 0.1 → 0.9.
    for (int i = 0; i < 5; ++i) {
        const float rough = 0.1f + 0.2f * float(i);
        const float x = -9.0f + 2.5f * float(i);
        addSphere(v, {x, 1.0f, 9.0f}, 1.0f, {{0.75f, 0.12f, 0.10f}, rough, 0});
        addSphere(v, {x, 1.0f, 12.0f}, 1.0f, {{0.95f, 0.80f, 0.45f}, rough, 1});
    }

    // Fog markers: 20 m pillars fanning out across the default view, 60 m to 3.2 km away.
    float d = 60.0f, angle = 0.25f;  // radians from +X toward -Z
    for (int i = 0; i < 7; ++i, d *= 1.95f, angle += 0.12f) {
        const glm::vec3 at{std::cos(angle) * d, 10.0f, -std::sin(angle) * d};
        addBox(v, at, {4, 10, 4}, {{0.65f, 0.65f, 0.65f}, 0.8f, 0});
    }
    return v;
}

void setMat4(const gl::Program& p, const char* name, const glm::mat4& m) {
    glUniformMatrix4fv(glGetUniformLocation(p.get(), name), 1, GL_FALSE, glm::value_ptr(m));
}
void setVec3(const gl::Program& p, const char* name, glm::vec3 v) {
    glUniform3fv(glGetUniformLocation(p.get(), name), 1, glm::value_ptr(v));
}
void setFloats(const gl::Program& p, const char* name, const float* v, int count) {
    glUniform1fv(glGetUniformLocation(p.get(), name), count, v);
}

// Light clip space [-1,1]^3 -> shadow-map texture coordinates and depth [0,1]^3.
const glm::mat4 kClipToTexture{0.5f, 0, 0, 0, 0, 0.5f, 0, 0, 0, 0, 0.5f, 0, 0.5f, 0.5f, 0.5f, 1};

}  // namespace

bool Renderer::init(const std::string& shaderDir) {
    shaderDir_ = shaderDir;
    reloadShaders();
    if (!pbr_ || !sky_ || !tonemap_ || !shadow_) return false;
    createShadowMap();

    const std::vector<Vertex> verts = buildTestScene();
    vertexCount_ = static_cast<GLsizei>(verts.size());

    GLuint id = 0;
    glCreateBuffers(1, &id);
    vertices_ = gl::Buffer(id);
    glNamedBufferStorage(id, static_cast<GLsizeiptr>(verts.size() * sizeof(Vertex)),
                         verts.data(), 0);

    glCreateVertexArrays(1, &id);
    vao_ = gl::VertexArray(id);
    glVertexArrayVertexBuffer(id, 0, vertices_.get(), 0, sizeof(Vertex));
    struct Attr {
        GLint size;
        GLuint offset;
    };
    const Attr attrs[] = {{3, offsetof(Vertex, pos)},
                          {3, offsetof(Vertex, normal)},
                          {3, offsetof(Vertex, color)},
                          {2, offsetof(Vertex, material)}};
    for (GLuint a = 0; a < 4; ++a) {
        glEnableVertexArrayAttrib(id, a);
        glVertexArrayAttribFormat(id, a, attrs[a].size, GL_FLOAT, GL_FALSE, attrs[a].offset);
        glVertexArrayAttribBinding(id, a, 0);
    }

    glCreateVertexArrays(1, &id);
    emptyVao_ = gl::VertexArray(id);
    return true;
}

void Renderer::reloadShaders() {
    struct Entry {
        gl::Program& program;
        const char* vert;
        const char* frag;
    };
    const Entry entries[] = {{pbr_, "pbr.vert", "pbr.frag"},
                             {sky_, "fullscreen.vert", "sky.frag"},
                             {tonemap_, "fullscreen.vert", "tonemap.frag"},
                             {shadow_, "shadow.vert", "shadow.frag"}};
    for (const Entry& e : entries) {
        std::string log;
        gl::Program p = gl::compileProgram(shaderDir_, e.vert, e.frag, log);
        if (!p) {
            std::fprintf(stderr, "%s failed, keeping previous program:\n%s\n", e.frag,
                         log.c_str());
            continue;
        }
        e.program = std::move(p);
    }
    std::printf("shaders loaded\n");
    std::fflush(stdout);
}

void Renderer::resizeTarget(glm::ivec2 size) {
    if (size == targetSize_) return;
    targetSize_ = size;

    GLuint id = 0;
    glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE, 1, &id);
    hdrColor_ = gl::Texture(id);
    glTextureStorage2DMultisample(id, kMsaaSamples, GL_RGBA16F, size.x, size.y, GL_TRUE);

    glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE, 1, &id);
    hdrDepth_ = gl::Texture(id);
    glTextureStorage2DMultisample(id, kMsaaSamples, GL_DEPTH_COMPONENT32F, size.x, size.y,
                                  GL_TRUE);

    glCreateFramebuffers(1, &id);
    hdrFbo_ = gl::Framebuffer(id);
    glNamedFramebufferTexture(id, GL_COLOR_ATTACHMENT0, hdrColor_.get(), 0);
    glNamedFramebufferTexture(id, GL_DEPTH_ATTACHMENT, hdrDepth_.get(), 0);
    if (glCheckNamedFramebufferStatus(id, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "HDR framebuffer incomplete (%dx%d)\n", size.x, size.y);
        std::abort();
    }
}

void Renderer::createShadowMap() {
    GLuint id = 0;
    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &id);
    shadowMap_ = gl::Texture(id);
    glTextureStorage3D(id, 1, GL_DEPTH_COMPONENT32F, shadow::kMapSize, shadow::kMapSize,
                       shadow::kCascades);
    // Hardware compare + linear filter = bilinear 2x2 PCF per tap.
    glTextureParameteri(id, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTextureParameteri(id, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // Outside the map counts as lit (depth 1 compares as "in front" for every receiver).
    glTextureParameteri(id, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTextureParameteri(id, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float border[4] = {1, 1, 1, 1};
    glTextureParameterfv(id, GL_TEXTURE_BORDER_COLOR, border);

    for (int i = 0; i < shadow::kCascades; ++i) {
        glCreateFramebuffers(1, &id);
        shadowFbos_[i] = gl::Framebuffer(id);
        glNamedFramebufferTextureLayer(id, GL_DEPTH_ATTACHMENT, shadowMap_.get(), 0, i);
        glNamedFramebufferDrawBuffer(id, GL_NONE);
        glNamedFramebufferReadBuffer(id, GL_NONE);
        if (glCheckNamedFramebufferStatus(id, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            std::fprintf(stderr, "shadow framebuffer %d incomplete\n", i);
            std::abort();
        }
    }
}

std::array<glm::mat4, shadow::kCascades> Renderer::drawShadows(const Camera& camera,
                                                               float aspect) {
    const auto cascades = shadow::fitCascades(camera.pos, camera.forward(), camera.fovY, aspect);
    std::array<glm::mat4, shadow::kCascades> toTexture{};

    glViewport(0, 0, shadow::kMapSize, shadow::kMapSize);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);  // slope-scaled bias; pbr.frag adds a normal offset too
    glUseProgram(shadow_.get());
    glBindVertexArray(vao_.get());
    for (int i = 0; i < shadow::kCascades; ++i) {
        const float clearDepth = 1.0f;
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbos_[i].get());
        glClearNamedFramebufferfv(shadowFbos_[i].get(), GL_DEPTH, 0, &clearDepth);
        setMat4(shadow_, "uLightViewProj", cascades[i].viewProj);
        // Both faces: the ground is a single-sided receiver, and closed meshes cast either way.
        glDrawArrays(GL_TRIANGLES, 0, vertexCount_);
        toTexture[i] = kClipToTexture * cascades[i].viewProj;
        shadowTexel_[i] = cascades[i].texelWorld;
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_DEPTH_TEST);
    return toTexture;
}

void Renderer::draw(const Camera& camera, int width, int height) {
    if (width <= 0 || height <= 0) return;  // minimised
    resizeTarget({width, height});

    const float aspect = float(width) / float(height);
    const glm::mat4 viewProj = camera.proj(aspect) * camera.view();
    const std::array<glm::mat4, shadow::kCascades> shadowMatrix = drawShadows(camera, aspect);
    glViewport(0, 0, width, height);

    // HDR pass: sky fills the background, geometry draws over it.
    glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_.get());
    const float clearDepth = 1.0f;
    glClearNamedFramebufferfv(hdrFbo_.get(), GL_DEPTH, 0, &clearDepth);

    glUseProgram(sky_.get());
    setMat4(sky_, "uInvViewProj", glm::inverse(viewProj));
    setVec3(sky_, "uCameraPos", camera.pos);
    glBindVertexArray(emptyVao_.get());
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glUseProgram(pbr_.get());
    setMat4(pbr_, "uViewProj", viewProj);
    setVec3(pbr_, "uCameraPos", camera.pos);
    setVec3(pbr_, "uCameraForward", camera.forward());
    glUniformMatrix4fv(glGetUniformLocation(pbr_.get(), "uShadowMatrix"), shadow::kCascades,
                       GL_FALSE, glm::value_ptr(shadowMatrix[0]));
    setFloats(pbr_, "uShadowFar", shadow::kSplits.data() + 1, shadow::kCascades);
    setFloats(pbr_, "uShadowTexel", shadowTexel_.data(), shadow::kCascades);
    glBindTextureUnit(1, shadowMap_.get());
    glBindVertexArray(vao_.get());
    glDrawArrays(GL_TRIANGLES, 0, vertexCount_);
    glDisable(GL_CULL_FACE);  // leave state the way ImGui expects
    glDisable(GL_DEPTH_TEST);

    // Tonemap to the window.
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glUseProgram(tonemap_.get());
    glBindTextureUnit(0, hdrColor_.get());
    glBindVertexArray(emptyVao_.get());
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

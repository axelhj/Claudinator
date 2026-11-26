#include "renderer.hpp"

#include "scene.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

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

std::uint64_t cellKey(grid::CellCoord c) {
    return std::uint64_t(std::uint32_t(c.x)) << 32 | std::uint32_t(c.z);
}

constexpr glm::vec3 kLodTints[] = {{1.0f, 0.45f, 0.45f}, {0.45f, 1.0f, 0.45f},
                                   {0.45f, 0.6f, 1.0f}};

}  // namespace

Renderer::Mesh Renderer::makeMesh(const std::vector<Vertex>& vertices, glm::dvec3 origin,
                                  int lod) {
    Mesh m;
    m.count = static_cast<GLsizei>(vertices.size());
    m.origin = origin;
    m.lod = lod;
    if (vertices.empty()) return m;
    m.bounds = cull::bounds(vertices);
    GLuint id = 0;
    glCreateBuffers(1, &id);
    m.vertices = gl::Buffer(id);
    glNamedBufferStorage(id, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                         vertices.data(), 0);
    return m;
}

void Renderer::uploadCell(grid::CellCoord cell, int lod, const std::vector<Vertex>& vertices,
                          const gen::Instances& plants) {
    const glm::dvec2 o = grid::cellOrigin(cell);
    const std::uint64_t key = cellKey(cell);
    const auto it = cells_.find(key);
    const bool had = it != cells_.end();
    Mesh m = makeMesh(vertices, {o.x, 0.0, o.y}, lod);
    leaving_.erase(key);
    if (had && it->second.count > 0) {
        it->second.fadeStart = now_;
        leaving_[key] = std::move(it->second);
        m.fadeStart = now_;
    }
    cells_[key] = std::move(m);
    plants_.uploadCell(cell, lod, plants, now_, had);
}

void Renderer::evictCell(grid::CellCoord cell) {
    cells_.erase(cellKey(cell));
    leaving_.erase(cellKey(cell));
    plants_.evictCell(cell);
}

void Renderer::setShowcase(const std::vector<Vertex>& vertices) {
    showcase_ = makeMesh(vertices, {0.0, plazaY_, 0.0}, 0);
}

void Renderer::setPlazaHeight(double y) {
    plazaY_ = y;
    testScene_.origin.y = showcase_.origin.y = y;
    plants_.setShowcaseOrigin({0.0, y, 0.0});
}

void Renderer::drawMeshes(const gl::Program& program, const glm::mat4& viewProj, int pass,
                          glm::dvec3 renderOrigin, bool tint, bool lodTint) {
    const cull::Frustum frustum = cull::frustum(viewProj);
    const GLint offsetLoc = glGetUniformLocation(program.get(), "uOffset");
    const GLint tintLoc = tint ? glGetUniformLocation(program.get(), "uTint") : -1;
    const GLint ditherLoc = glGetUniformLocation(program.get(), "uDither");
    const GLint fadeLoc = glGetUniformLocation(program.get(), "uFade");
    int drawn = 0;
    long long triangles = 0;
    glBindVertexArray(vao_.get());
    // dither: 0 = whole mesh, 1 = fading in, 2 = fading out (camera pass only).
    auto drawOne = [&](const Mesh& m, int dither = 0) {
        if (m.count == 0) return;
        const glm::vec3 offset(m.origin - renderOrigin);  // exact in doubles, then small
        if (!cull::visible(frustum, m.bounds.offset(offset))) return;
        ++drawn;
        triangles += m.count / 3;
        glUniform3fv(offsetLoc, 1, glm::value_ptr(offset));
        if (tint) {
            const glm::vec3 t = lodTint ? kLodTints[m.lod] : glm::vec3(1.0f);
            glUniform3fv(tintLoc, 1, glm::value_ptr(t));
        }
        glUniform1i(ditherLoc, dither);
        glUniform1f(fadeLoc, float(std::clamp((now_ - m.fadeStart) / kLodFadeSeconds, 0.0, 1.0)));
        glVertexArrayVertexBuffer(vao_.get(), 0, m.vertices.get(), 0, sizeof(Vertex));
        glDrawArrays(GL_TRIANGLES, 0, m.count);
    };
    drawOne(testScene_);
    drawOne(showcase_);
    for (const auto& [key, m] : cells_) drawOne(m, pass == 0 && m.fadeStart >= 0.0 ? 1 : 0);
    if (pass == 0)
        for (const auto& [key, m] : leaving_) drawOne(m, 2);
    glUniform1i(ditherLoc, 0);
    gpuTimer_.mark(pass > 0 ? kGpuShadowMeshes : kGpuMeshes);
    // Plants: two-sided (leaf cards), so no back-face culling.
    const GLboolean culling = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);
    const Instancing::Counts c = plants_.draw(program, viewProj, renderOrigin, eye_, pass > 0, now_);
    if (culling) glEnable(GL_CULL_FACE);
    gpuTimer_.mark(pass > 0 ? kGpuShadowPlants : kGpuPlants);
    stats_.meshes[pass] = drawn;
    stats_.triangles[pass] = triangles + c.triangles;
    stats_.plants[pass] = c.instances;
}

bool Renderer::init(const std::string& shaderDir) {
    shaderDir_ = shaderDir;
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);  // blurry env mips filter across face edges
    reloadShaders();
    if (!pbr_ || !sky_ || !tonemap_ || !shadow_ || !ocean_.program || !skyBake_.ready() ||
        !materials_.ready())
        return false;
    createShadowMap();
    testScene_ = makeMesh(buildTestScene(), glm::dvec3(0.0), 0);
    plants_.init();
    gpuTimer_.init();
    plantsReady_ = true;
    impostors_.bake(shaderDir_, plants_, materials_.albedo());
    plants_.setShowcase(gen::packPlants(gen::plantShowcase()), {0.0, plazaY_, 0.0});

    GLuint id = 0;
    glCreateVertexArrays(1, &id);
    vao_ = gl::VertexArray(id);
    struct Attr {
        GLint size;
        GLuint offset;
    };
    const Attr attrs[] = {{3, offsetof(Vertex, pos)},
                          {3, offsetof(Vertex, normal)},
                          {2, offsetof(Vertex, uv)},
                          {3, offsetof(Vertex, color)},
                          {1, offsetof(Vertex, material)},
                          {1, offsetof(Vertex, windowId)}};
    for (GLuint a = 0; a < 6; ++a) {
        glEnableVertexArrayAttrib(id, a);
        if (a >= 4) glVertexArrayAttribIFormat(id, a, 1, GL_UNSIGNED_INT, attrs[a].offset);
        else glVertexArrayAttribFormat(id, a, attrs[a].size, GL_FLOAT, GL_FALSE, attrs[a].offset);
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
                             {shadow_, "shadow.vert", "shadow.frag"},
                             {ocean_.program, "ocean.vert", "ocean.frag"}};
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
    // Bakes read shaders too, so F5 re-bakes the sky and materials.
    skyBake_.bake(shaderDir_);
    materials_.bake(shaderDir_);
    if (plantsReady_) impostors_.bake(shaderDir_, plants_, materials_.albedo());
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
                                                               float aspect,
                                                               glm::dvec3 renderOrigin) {
    const auto cascades = shadow::fitCascades(camera.pos, camera.forward(), camera.fovY, aspect);
    std::array<glm::mat4, shadow::kCascades> toTexture{};

    glViewport(0, 0, shadow::kMapSize, shadow::kMapSize);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);  // slope-scaled bias; pbr.frag adds a normal offset too
    glUseProgram(shadow_.get());
    setVec3(shadow_, "uFacing", shadow::kSunDir);
    setVec3(shadow_, "uEye", eye_);
    glBindTextureUnit(6, impostors_.albedo());
    glBindTextureUnit(7, impostors_.normal());
    for (int i = 0; i < shadow::kCascades; ++i) {
        const float clearDepth = 1.0f;
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbos_[i].get());
        glClearNamedFramebufferfv(shadowFbos_[i].get(), GL_DEPTH, 0, &clearDepth);
        setMat4(shadow_, "uLightViewProj", cascades[i].viewProj);
        // Both faces: the ground is a single-sided receiver, and closed meshes cast either way.
        drawMeshes(shadow_, cascades[i].viewProj, 1 + i, renderOrigin, false, false);
        toTexture[i] = kClipToTexture * cascades[i].viewProj;
        shadowTexel_[i] = cascades[i].texelWorld;
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_DEPTH_TEST);
    return toTexture;
}

void Renderer::draw(const Camera& worldCamera, int width, int height, bool lodTint,
                    double seconds) {
    if (width <= 0 || height <= 0) return;  // minimised
    resizeTarget({width, height});
    gpuTimer_.begin();
    now_ = seconds;
    std::erase_if(leaving_, [this](const auto& kv) { return now_ - kv.second.fadeStart >= kLodFadeSeconds; });
    fading_ = !leaving_.empty();
    for (auto& [key, m] : cells_)
        if (m.fadeStart >= 0.0 && now_ - m.fadeStart >= kLodFadeSeconds) m.fadeStart = -1.0;
    fading_ = plants_.updateFades(now_) || fading_;
    std::copy(gpuTimer_.ms().begin(), gpuTimer_.ms().end(), stats_.gpuMs.begin());

    // Render space = world minus the origin of the camera's cell (xz only: fog needs real y).
    // Snapping to cells keeps the shadow texel snap stable except when crossing a cell.
    const glm::dvec2 o = grid::cellOrigin(grid::cellAt(worldCamera.pos.x, worldCamera.pos.z));
    const glm::dvec3 renderOrigin{o.x, 0.0, o.y};
    Camera camera = worldCamera;
    camera.pos = glm::vec3(glm::dvec3(worldCamera.pos) - renderOrigin);
    eye_ = camera.pos;

    stats_.total = (testScene_.count > 0) + (showcase_.count > 0);
    for (const auto& [key, m] : cells_) stats_.total += m.count > 0;

    const float aspect = float(width) / float(height);
    const glm::mat4 viewProj = camera.proj(aspect) * camera.view();
    const std::array<glm::mat4, shadow::kCascades> shadowMatrix =
        drawShadows(camera, aspect, renderOrigin);
    glViewport(0, 0, width, height);

    // HDR pass: sky fills the background, geometry draws over it. Reversed Z (Camera::proj):
    // depth 0 is far.
    glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_.get());
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    glDepthFunc(GL_GREATER);
    const float clearDepth = 0.0f;
    glClearNamedFramebufferfv(hdrFbo_.get(), GL_DEPTH, 0, &clearDepth);

    glUseProgram(sky_.get());
    setMat4(sky_, "uInvViewProj", glm::inverse(viewProj));
    setVec3(sky_, "uCameraPos", camera.pos);
    glBindVertexArray(emptyVao_.get());
    glDrawArrays(GL_TRIANGLES, 0, 3);
    gpuTimer_.mark(kGpuSky);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glUseProgram(pbr_.get());
    setMat4(pbr_, "uViewProj", viewProj);
    setVec3(pbr_, "uCameraPos", camera.pos);
    setVec3(pbr_, "uEye", camera.pos);
    setVec3(pbr_, "uCameraForward", camera.forward());
    glUniform1ui(glGetUniformLocation(pbr_.get(), "uDebugOff"), debugOff_);
    glUniform2f(glGetUniformLocation(pbr_.get(), "uRenderOrigin"), float(o.x), float(o.y));
    glUniformMatrix4fv(glGetUniformLocation(pbr_.get(), "uShadowMatrix"), shadow::kCascades,
                       GL_FALSE, glm::value_ptr(shadowMatrix[0]));
    setFloats(pbr_, "uShadowFar", shadow::kSplits.data() + 1, shadow::kCascades);
    setFloats(pbr_, "uShadowTexel", shadowTexel_.data(), shadow::kCascades);
    glUniform3fv(glGetUniformLocation(pbr_.get(), "uSkySH"), 9,
                 glm::value_ptr(skyBake_.irradiance()[0]));
    glBindTextureUnit(1, shadowMap_.get());
    glBindTextureUnit(2, skyBake_.envMap());
    glBindTextureUnit(3, materials_.albedo());
    glBindTextureUnit(4, materials_.detail());
    glBindTextureUnit(6, impostors_.albedo());
    glBindTextureUnit(7, impostors_.normal());
    drawMeshes(pbr_, viewProj, 0, renderOrigin, true, lodTint);
    glDisable(GL_CULL_FACE);  // leave state the way ImGui expects
    glDisable(GL_DEPTH_TEST);

    // The sea, over the opaque scene (it reads that scene's depth).
    ocean_.copyDepth(hdrFbo_.get(), {width, height});
    ocean_.draw(viewProj, camera.pos, o, float(std::fmod(seconds, 3600.0)), skyBake_.envMap(),
                emptyVao_.get());
    gpuTimer_.mark(kGpuOcean);
    glDepthFunc(GL_LESS);
    glClipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE);

    // Tonemap to the window.
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glUseProgram(tonemap_.get());
    glBindTextureUnit(0, hdrColor_.get());
    glBindVertexArray(emptyVao_.get());
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    gpuTimer_.mark(kGpuTonemap);
}

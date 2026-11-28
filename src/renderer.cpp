#include "renderer.hpp"

#include "gen/car.hpp"
#include "scene.hpp"
#include "world.hpp"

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

constexpr float kFadeSlack = 2.5f;  // m: a fading-out cell mesh's shadow lookup, past the new LOD's parts (pbr.frag)
constexpr glm::vec3 kLodTints[] = {{1.0f, 0.45f, 0.45f}, {0.45f, 1.0f, 0.45f},
                                   {0.45f, 0.6f, 1.0f}};

}  // namespace

void Renderer::setShowcase(const std::vector<Vertex>& vertices) {
    showcase_ = makeGpuMesh(pack::indexed(vertices), {0.0, plazaY_, 0.0}, 0, true);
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
    const GLint slackLoc = glGetUniformLocation(program.get(), "uShadowSlack");  // see pbr.frag
    int drawn = 0;
    long long triangles = 0;
    glBindVertexArray(vao_.get());
    // dither: 0 = whole mesh, 1 = fading in, 2 = fading out (camera pass only).
    auto drawOne = [&](const GpuMesh& m, int dither = 0) {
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
        glUniform1f(slackLoc, dither == 2 ? kFadeSlack : 0.0f);  // the old LOD clears the new one's casters
        glUniform1f(fadeLoc, float(std::clamp((now_ - m.fadeStart) / kLodFadeSeconds, 0.0, 1.0)));
        glVertexArrayVertexBuffer(vao_.get(), 0, m.buffer.get(), 0, sizeof(PackedVertex));
        glVertexArrayElementBuffer(vao_.get(), m.buffer.get());
        glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_INT,
                       reinterpret_cast<const void*>(m.indexOffset));
    };
    drawOne(testScene_);
    drawOne(showcase_);
    for (const auto& [key, m] : cells_.cells()) drawOne(m, pass == 0 && m.fadeStart >= 0.0 ? 1 : 0);
    if (pass == 0) {
        for (const auto& [key, m] : cells_.leaving()) drawOne(m, 2);
        const glm::ivec2 at = farMask_.update(cells_, glm::dvec2(renderOrigin.x + eye_.x, renderOrigin.z + eye_.z), {renderOrigin.x, renderOrigin.z});
        glUniform3i(glGetUniformLocation(program.get(), "uFarMask"), at.x, at.y, 1);  // see far_mask.hpp
        for (const auto& [key, m] : far_) drawOne(m);
        glUniform3i(glGetUniformLocation(program.get(), "uFarMask"), 0, 0, 0);
    }
    glUniform1i(ditherLoc, 0), glUniform1f(slackLoc, 0.0f);
    for (const Skinned& c : characters_) triangles += c.draw(program);
    for (const auto& [key, v] : vehicles_) triangles += v.draw(program);
    for (const auto& [key, f] : fences_) triangles += f.draw(program);
    glBindVertexArray(vao_.get());
    gpuTimer_.mark(pass > 0 ? kGpuShadowMeshes : kGpuMeshes);
    // Plants: opaque parts first with early depth tests (closed meshes, culled); then the
    // cut-outs two-sided (leaf cards): their depth alone, then shaded where their depth is the
    // one kept (early equal test), so overlapping leaves are lit once.
    const GLboolean culling = glIsEnabled(GL_CULL_FACE);
    Instancing::Counts c;
    if (pass == 0) {
        for (const gl::Program* p : {&pbrSolid_, &pbrDepth_}) {
            glUseProgram(p->get());
            glUniform3f(glGetUniformLocation(p->get(), "uTint"), 1.0f, 1.0f, 1.0f);
        }
        glUseProgram(pbrSolid_.get());
        c = plants_.draw(pbrSolid_, viewProj, renderOrigin, eye_, false, now_, Instancing::Only::Solid);
        glDisable(GL_CULL_FACE);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glUseProgram(pbrDepth_.get());
        plants_.draw(pbrDepth_, viewProj, renderOrigin, eye_, false, now_, Instancing::Only::Cutout);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthFunc(GL_GEQUAL);
        glDepthMask(GL_FALSE);
        glUseProgram(pbrSolid_.get());
        const Instancing::Counts rest =
            plants_.draw(pbrSolid_, viewProj, renderOrigin, eye_, false, now_, Instancing::Only::Cutout);
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_GREATER);
        glUseProgram(program.get());
        c.instances += rest.instances, c.triangles += rest.triangles;
    } else {
        glDisable(GL_CULL_FACE);
        c = plants_.draw(program, viewProj, renderOrigin, eye_, true, now_, Instancing::Only::All);
    }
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
    if (!pbr_ || !pbrSolid_ || !pbrDepth_ || !sky_ || !clouds_.march || !clouds_.blur || !clouds_.up || !tonemap_ || !shadow_ || !ocean_.program || !skyBake_.ready() ||
        !materials_.ready())
        return false;
    createShadowMap();
    testScene_ = makeGpuMesh(pack::indexed(buildTestScene()), glm::dvec3(0.0), 0, true);
    plants_.init();
    gpuTimer_.init();
    plantsReady_ = true;
    glBindTextureUnit(9, materials_.leaves());
    impostors_.bake(shaderDir_, plants_, materials_.albedo());
    plants_.setShowcase(gen::packPlants(gen::plantShowcase()), {0.0, plazaY_, 0.0});

    GLuint id = 0;
    glCreateVertexArrays(1, &id);
    vao_ = gl::VertexArray(id);
    setPackedVertexFormat(id);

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
                             {pbrSolid_, "pbr.vert", "pbr_solid.frag"},
                             {pbrDepth_, "pbr.vert", "pbr_depth.frag"},
                             {sky_, "fullscreen.vert", "sky.frag"},
                             {clouds_.march, "fullscreen.vert", "clouds.frag"},
                             {clouds_.blur, "fullscreen.vert", "cloud_blur.frag"},
                             {clouds_.up, "fullscreen.vert", "cloud_up.frag"},
                             {tonemap_, "fullscreen.vert", "tonemap.frag"},
                             {shadow_, "shadow.vert", "shadow.frag"},
                             {ocean_.program, "ocean.vert", "ocean.frag"},
                             {markers_.program, "marker.vert", "marker.frag"},
                             {particles_.program, "particle.vert", "particle.frag"}};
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
    glBindTextureUnit(9, materials_.leaves());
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

void Renderer::setPbrFrame(const gl::Program& p, const Camera& camera, const glm::mat4& viewProj,
                           const std::array<glm::mat4, shadow::kCascades>& shadowMatrix, float cloudTime,
                           glm::vec2 origin) {
    glUseProgram(p.get());
    setMat4(p, "uViewProj", viewProj);
    setVec3(p, "uCameraPos", camera.pos);
    setVec3(p, "uEye", camera.pos);
    setVec3(p, "uCameraForward", camera.forward());
    glUniform1ui(glGetUniformLocation(p.get(), "uDebugOff"), debugOff_);
    glUniform1f(glGetUniformLocation(p.get(), "uCloudTime"), cloudTime);
    glUniform2f(glGetUniformLocation(p.get(), "uRenderOrigin"), origin.x, origin.y);
    glUniformMatrix4fv(glGetUniformLocation(p.get(), "uShadowMatrix"), shadow::kCascades, GL_FALSE,
                       glm::value_ptr(shadowMatrix[0]));
    setFloats(p, "uShadowFar", shadow::kSplits.data() + 1, shadow::kCascades);
    setFloats(p, "uShadowTexel", shadowTexel_.data(), shadow::kCascades);
    glUniform3fv(glGetUniformLocation(p.get(), "uSkySH"), 9, glm::value_ptr(skyBake_.irradiance()[0]));
    // Knocked fence panels: a, then b and height, in render space.
    std::vector<glm::vec4> holes;
    const glm::dvec3 o(origin.x, 0.0, origin.y);
    for (const phys::FenceHole& h : fenceHoles_) {
        holes.push_back(glm::vec4(glm::vec3(h.a - o), 0.0f));
        holes.push_back(glm::vec4(glm::vec3(h.b - o), h.height));
    }
    glUniform1i(glGetUniformLocation(p.get(), "uFenceHoleCount"), GLint(fenceHoles_.size()));
    if (!holes.empty())
        glUniform4fv(glGetUniformLocation(p.get(), "uFenceHoles"), GLsizei(holes.size()), glm::value_ptr(holes[0]));
}

void Renderer::draw(const Camera& worldCamera, int width, int height, bool lodTint,
                    double seconds, double cloudSeconds) {
    if (width <= 0 || height <= 0) return;  // minimised
    resizeTarget({width, height});
    gpuTimer_.begin();
    std::copy(gpuTimer_.ms().begin(), gpuTimer_.ms().end(), stats_.gpuMs.begin());

    // Render space = world minus the origin of the camera's cell (xz only: fog needs real y).
    // Snapping to cells keeps the shadow texel snap stable except when crossing a cell.
    const glm::dvec2 o = grid::cellOrigin(grid::cellAt(worldCamera.pos.x, worldCamera.pos.z));
    const glm::dvec3 renderOrigin{o.x, 0.0, o.y};
    Camera camera = worldCamera;
    camera.pos = glm::vec3(glm::dvec3(worldCamera.pos) - renderOrigin);
    eye_ = camera.pos;

    stats_.total = (testScene_.count > 0) + (showcase_.count > 0);
    for (const auto& [key, m] : cells_.cells()) stats_.total += m.count > 0;

    // The environment cubemap follows the drifting clouds (reflections in glass and sea).
    const float cloudTime = float(std::fmod(cloudSeconds, 86400.0));
    if (std::abs(seconds - envRefreshed_) >= kEnvRefreshSeconds) {
        skyBake_.refresh(worldCamera.pos, cloudTime);
        envRefreshed_ = seconds;
    }

    for (Skinned& c : characters_) c.prepare(renderOrigin);
    for (auto& [key, v] : vehicles_) v.prepare(renderOrigin);
    for (auto& [key, f] : fences_) f.prepare(renderOrigin);
    const float aspect = float(width) / float(height);
    const glm::mat4 viewProj = camera.proj(aspect) * camera.view();
    const std::array<glm::mat4, shadow::kCascades> shadowMatrix =
        drawShadows(camera, aspect, renderOrigin);
    glViewport(0, 0, width, height);

    // HDR pass: geometry, then the sky where nothing was drawn. Reversed Z (Camera::proj):
    // depth 0 is far.
    glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_.get());
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    glDepthFunc(GL_GREATER);
    const float clearDepth = 0.0f;
    glClearNamedFramebufferfv(hdrFbo_.get(), GL_DEPTH, 0, &clearDepth);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    for (const gl::Program* p : {&pbrSolid_, &pbrDepth_, &pbr_})
        setPbrFrame(*p, camera, viewProj, shadowMatrix, cloudTime, glm::vec2(float(o.x), float(o.y)));
    glBindTextureUnit(8, skyBake_.cloudMap());
    glBindTextureUnit(1, shadowMap_.get());
    glBindTextureUnit(2, skyBake_.envMap());
    glBindTextureUnit(3, materials_.albedo());
    glBindTextureUnit(4, materials_.detail());
    glBindTextureUnit(9, materials_.leaves());
    glBindTextureUnit(6, impostors_.albedo());
    glBindTextureUnit(7, impostors_.normal());
    drawMeshes(pbr_, viewProj, 0, renderOrigin, true, lodTint);
    glDisable(GL_CULL_FACE);  // leave state the way ImGui expects

    // Sky: the fullscreen triangle is at depth 0 (far), so GEQUAL passes only empty pixels.
    glDepthFunc(GL_GEQUAL);
    glDepthMask(GL_FALSE);
    glUseProgram(sky_.get());
    setMat4(sky_, "uInvViewProj", glm::inverse(viewProj));
    setVec3(sky_, "uCameraPos", camera.pos);
    glBindVertexArray(emptyVao_.get());
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_GREATER);
    glDisable(GL_DEPTH_TEST);
    gpuTimer_.mark(kGpuSky);

    // The sea, over the opaque scene (it reads that scene's depth).
    ocean_.copyDepth(hdrFbo_.get(), {width, height});
    ocean_.draw(viewProj, camera.pos, o, float(std::fmod(seconds, 3600.0)), cloudTime,
                skyBake_.envMap(), emptyVao_.get());
    // Markers and smoke stay near the ground, under the cloud layer: seen from below it they
    // lie in front of every cloud, so they go over the clouds; from above, the clouds over them.
    const auto lowLights = [&] {
        markers_.draw(viewProj, renderOrigin, seconds, emptyVao_.get());
        particles_.draw(camera.view(), viewProj, renderOrigin, camera.pos, Camera::kNear, camera.far(), ocean_.depth(), emptyVao_.get());
    };
    constexpr float kCloudBase = 1200.0f;  // = clouds.glsl
    const bool underClouds = camera.pos.y < kCloudBase;
    if (!underClouds) lowLights();
    gpuTimer_.mark(kGpuOcean);

    // Clouds over everything, marched up to the opaque scene's depth (the sea lies below them).
    clouds_.draw(hdrFbo_.get(), {width, height}, glm::inverse(viewProj), camera.pos, glm::vec2(o),
                 cloudTime, ocean_.depth(), skyBake_.cloudMap(), emptyVao_.get());
    if (underClouds) lowLights();
    gpuTimer_.mark(kGpuClouds);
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

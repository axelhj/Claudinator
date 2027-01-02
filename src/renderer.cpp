#include "renderer_backend.hpp"
#include "interior_draw.hpp"
#include "street_lights.hpp"
#include "coast_reflection.hpp"
#include "app_window.hpp"
#include "cull.hpp"
#include "vulkan_context.hpp"
#include "vulkan_draw.hpp"
#include "vulkan_draw_bindings.hpp"
#include "vulkan_mesh.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_scene_target.hpp"
#include "vulkan_shader.hpp"
#include <stdexcept>
namespace {
constexpr int kGroundBackup = -2;
constexpr glm::vec3 kLodTint[] = {{1.0f, 0.45f, 0.45f}, {0.45f, 1.0f, 0.45f},
                                 {0.45f, 0.6f, 1.0f}};
}
Renderer::Renderer() : backend_(std::make_unique<Backend>()) {}
Renderer::~Renderer() = default;
Renderer::Renderer(Renderer&&) noexcept = default;
Renderer& Renderer::operator=(Renderer&&) noexcept = default;
bool Renderer::init(const std::string& shaderDir, std::function<void()> pump, unsigned renderFlags, float drawDistanceScale, gen::TreeLook look) {
    backend_->treeLook=look;
    backend_->drawDistance.reset(drawDistanceScale);
    backend_->distanceScale = backend_->vegetationScale = drawDistanceScale;
    backend_->debugOff = renderFlags;
    backend_->shaderDir = shaderDir;
    prepareTonemap();
    backend_->initShadow();
    backend_->bindings = vk::DrawBindings::create(appGraphicsContext(), 4096, backend_->shadowLayout);
    backend_->buildShaders(appShaderLoader(shaderDir));
    if (pump) pump();
    return bool(backend_->pipeline);
}
void Renderer::Backend::buildShaders(const ShaderLoader& load) {
    auto& b = *this;
    vk::PipelineBatch batch; std::string log;
    const auto vertex = expandIncludes("pbr.vert", load, log);
    const ShaderLoader pbrLoad = [&](const std::string& name) -> std::optional<std::string> {
        if (name == "pbr_vulkan.frag" || name == "pbr_ground_backup.frag") {
            std::string source = "#version 460 core\n#define PBR_VULKAN_CASCADES\n";
            if (name == "pbr_ground_backup.frag") source += "#define PBR_GROUND_BACKUP\n";
            return source + "#include \"pbr.frag\"\n";
        }
        if (name == "pbr_instanced.vert")
            return "#version 460 core\n#define PBR_INSTANCED\n#include \"pbr.vert\"\n";
        if (name == "shadow_instanced.vert")
            return "#version 460 core\n#define PBR_INSTANCED\n#include \"shadow.vert\"\n";
        if (name == "character.vert" || name == "character_shadow.vert") {
            std::string source = "#version 460 core\n#define PBR_GPU_SKIN\n#define PBR_CHARACTER_SKIN\n";
            return source + (name == "character.vert" ? "#include \"pbr.vert\"\n" : "#include \"shadow.vert\"\n");
        }
        return load(name);
    };
    const auto fragment = expandIncludes("pbr_vulkan.frag", pbrLoad, log);
    if (!vertex || !fragment) throw std::runtime_error(log);
    const auto pair = vk::compileProgram(*vertex, *fragment, log);
    if (!pair) throw std::runtime_error(log);
    const std::array attributes{vk::kPackedAttributes[0], vk::kPackedAttributes[1], vk::kPackedAttributes[2], vk::kPackedAttributes[3], vk::kPackedAttributes[4]};
    vk::PipelineInfo opaqueInfo{
        appSceneTarget().renderPass(), b.bindings->layout(), pair.vertex, pair.fragment,
        std::span(&vk::kPackedBinding, 1), attributes, true
    };
    opaqueInfo.cullMode = VK_CULL_MODE_BACK_BIT;
    auto pipeline = vk::GraphicsPipeline::create(appGraphicsContext().device(), opaqueInfo);
    {
        const auto backup = expandIncludes("pbr_ground_backup.frag", pbrLoad, log);
        if (!backup) throw std::runtime_error(log);
        const auto shaders = vk::compileProgram(*vertex, *backup, log);
        if (!shaders) throw std::runtime_error(log);
        b.groundBackupPipeline = vk::GraphicsPipeline::create(appGraphicsContext().device(), {
            appSceneTarget().renderPass(), b.bindings->layout(), shaders.vertex, shaders.fragment,
            std::span(&vk::kPackedBinding, 1), attributes, true
        });
    }
    const auto instanceSource = expandIncludes("pbr_instanced.vert", pbrLoad, log);
    if (!instanceSource) throw std::runtime_error(log);
    const auto instances = vk::compileProgram(*instanceSource, *fragment, log);
    if (!instances) throw std::runtime_error(log);
    constexpr std::array plantBindings{vk::kPackedBinding, VkVertexInputBindingDescription{
        1, sizeof(gen::Instance), VK_VERTEX_INPUT_RATE_INSTANCE}};
    const std::array plantAttributes{attributes[0], attributes[1], attributes[2], attributes[3], attributes[4],
        VkVertexInputAttributeDescription{6, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(gen::Instance, pos)},
        VkVertexInputAttributeDescription{7, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(gen::Instance, tint)}};
    b.plantPipeline = vk::GraphicsPipeline::create(appGraphicsContext().device(), {
        appSceneTarget().renderPass(), b.bindings->layout(), instances.vertex, instances.fragment,
        plantBindings, plantAttributes, true
    });
    b.initAlpha(pbrLoad, *vertex, *instanceSource, plantBindings, attributes, plantAttributes);
    const auto shadowVertex = expandIncludes("shadow.vert", load, log);
    const auto shadowFragment = expandIncludes("shadow.frag", load, log);
    if (!shadowVertex || !shadowFragment) throw std::runtime_error(log);
    const auto shadowShaders = vk::compileProgram(*shadowVertex, *shadowFragment, log);
    if (!shadowShaders) throw std::runtime_error(log);
    const std::array shadowAttributes{attributes[0], attributes[1], attributes[2], attributes[4]};
    const auto makeShadowPipeline = [&](const vk::ShaderProgram& shaders,
                                        std::span<const VkVertexInputBindingDescription> streams,
                                        std::span<const VkVertexInputAttributeDescription> inputs) {
        vk::PipelineInfo info{b.shadows[0]->renderPass(), b.bindings->layout(), shaders.vertex, shaders.fragment,
                              streams, inputs, true};
        info.depthBias = {-2.0f, -1.5f};
        return vk::GraphicsPipeline::create(appGraphicsContext().device(), info);
    };
    b.shadowPipeline = makeShadowPipeline(shadowShaders, std::span(&vk::kPackedBinding, 1), shadowAttributes);
    const auto plantShadow = expandIncludes("shadow_instanced.vert", pbrLoad, log);
    if (!plantShadow) throw std::runtime_error(log);
    const auto plantShadowShaders = vk::compileProgram(*plantShadow, *shadowFragment, log);
    if (!plantShadowShaders) throw std::runtime_error(log);
    const std::array plantShadowAttributes{shadowAttributes[0], shadowAttributes[1], shadowAttributes[2],
        shadowAttributes[3], plantAttributes[5], plantAttributes[6]};
    b.plantShadowPipeline = makeShadowPipeline(plantShadowShaders, plantBindings, plantShadowAttributes);
    const auto characterVertex = expandIncludes("character.vert", pbrLoad, log);
    const auto characterShadowVertex = expandIncludes("character_shadow.vert", pbrLoad, log);
    if (!characterVertex || !characterShadowVertex) throw std::runtime_error(log);
    const auto character = vk::compileProgram(*characterVertex, *fragment, log);
    if (!character) throw std::runtime_error(log);
    const auto characterShadow = vk::compileProgram(*characterShadowVertex, *shadowFragment, log);
    if (!characterShadow) throw std::runtime_error(log);
    constexpr std::array skinBindings{vk::kPackedBinding, Backend::kSkinBinding};
    const std::array skinAttributes{attributes[0], attributes[1], attributes[2], attributes[3], attributes[4],
                                    Backend::kSkinJoints, Backend::kSkinWeights};
    const std::array skinShadowAttributes{shadowAttributes[0], shadowAttributes[1], shadowAttributes[2],
                                          shadowAttributes[3], Backend::kSkinJoints, Backend::kSkinWeights};
    auto skinInfo = opaqueInfo;
    skinInfo.vertex = character.vertex;
    skinInfo.fragment = character.fragment;
    skinInfo.bindings = skinBindings;
    skinInfo.attributes = skinAttributes;
    b.skinPipeline = vk::GraphicsPipeline::create(appGraphicsContext().device(), skinInfo);
    b.skinShadowPipeline = makeShadowPipeline(characterShadow, skinBindings, skinShadowAttributes);
    const auto skyVertex = expandIncludes("fullscreen.vert", load, log);
    const auto skyFragment = expandIncludes("sky.frag", load, log);
    if (!skyVertex || !skyFragment) throw std::runtime_error(log);
    const auto skyShaders = vk::compileProgram(*skyVertex, *skyFragment, log);
    if (!skyShaders) throw std::runtime_error(log);
    vk::PipelineInfo skyInfo{appSceneTarget().renderPass(), b.bindings->layout(),
                             skyShaders.vertex, skyShaders.fragment, {}, {}, true};
    skyInfo.depthCompare = VK_COMPARE_OP_GREATER_OR_EQUAL;
    skyInfo.writeDepth = false;
    b.skyPipeline = vk::GraphicsPipeline::create(appGraphicsContext().device(), skyInfo);
    b.initEffects(load); b.initOcean(load);
    b.initClouds(load);
    batch.finish();
    b.bakeMaterials(load);
    b.pipeline = std::move(pipeline);
}
void Renderer::draw(const Camera& camera, int width, int height, bool lodTint, double seconds, double cloudSeconds) {
    auto& b = *backend_;
    if (width <= 0 || height <= 0) return;
    b.size = {width, height};
    b.stats.meshes.fill(0); b.stats.triangles.fill(0);
    b.stats.plantLoad={};
    b.stats.plants.fill(0); b.stats.treeDraws = b.stats.rootDraws = 0;
    b.stats.total = int(b.cells.size() + b.far.size());
    const auto eye = camera.precisePosition();
    const auto cell = grid::cellAt(eye.x, eye.z);
    const auto gridOrigin = grid::cellOrigin(cell);
    const glm::dvec3 origin(gridOrigin.x, 0.0, gridOrigin.y);
    const glm::vec3 localEye(eye - origin);
    b.updateFarCoverage({eye.x, eye.z}); b.updateCoverage(eye);
    b.coastReflection=coastReflectionWeight(camera,b.debugOff);
    auto projection = camera.proj(float(width) / float(height));
    projection[1][1] *= -1.0f;
    const auto effectsViewProj = projection * camera.viewRotation();
    b.updateEffects(camera, seconds, effectsViewProj);
    const auto viewProj = glm::translate(effectsViewProj, -localEye);
    const auto visible = cull::frustum(viewProj, true);
    b.prepareStreet(viewProj,localEye,origin);
    const glm::vec2 lens(float(width) / float(height), camera.fovY);
    const auto forward = camera.forward();
    shadow::Sample view{origin, localEye, forward, lens, seconds, b.now};
    view.source=b.light.key;
    unsigned refresh = 0;
    auto cascades = b.cachedCascades;
    for (int i=0; i<shadow::kCascades; ++i) {
        const auto& sample = b.shadowSamples[i];
        if (sample.time < 0 || (!(b.debugOff & kNoShadows) &&
            (sample.stale(i,view) || b.vehicleCasters.moved(i,sample,cascades[i])))) refresh |= 1u << i;
    }
    if (!(b.debugOff & kNoShadows)) refresh=shadow::stagger(refresh,b.shadowSamples,seconds,b.previousShadowTime);
    b.previousShadowTime=seconds;
    for (int i=0; i<shadow::kCascades; ++i) if (refresh & (1u << i)) {
        cascades[i] = shadow::fitCascade(localEye, forward, lens.y, lens.x, shadow::kSplits[i], shadow::kSplits[i+1], view.source);
        const glm::mat4 clipToVulkan{1, 0, 0, 0, 0, -1, 0, 0, 0, 0, -.5f, 0, 0, 0, .5f, 1};
        cascades[i].viewProj = clipToVulkan * cascades[i].viewProj;
    }
    auto prepare = [&b, view, cascades, refresh](VkCommandBuffer commands) {
        b.bindings->reset();
        fire::FacadeBlock facades;
        facades.pack(b.facades,view.origin);
        if (b.light.glow>.005f) lighting::streetLights(facades,b.cells,view.origin,view.eye);
        lighting::signals(facades,b.particles,view.origin,view.eye,b.beacons);
        b.bindings->setDaylight(b.light.uniforms(),facades);
        if (b.stageQuery) vkCmdResetQueryPool(commands, b.stageQuery, 0, 1);
        b.recordCoverage(commands);
        b.bindSceneSnapshots();
        const auto size = appSceneTarget().extent();
        b.size = {int(size.width), int(size.height)};
        b.prepareCloudTargets();
        b.prepareAlphaTargets();
        b.queriesReady=b.gpuQueries && b.timing.record();
        if (b.queriesReady) vkCmdResetQueryPool(commands, b.gpuQueries, 0, 2 * Renderer::kGpuSections);
        if (refresh) {
            b.drawShadows(commands, cascades, view, refresh);
            b.cachedCascades = cascades;
        }
    };
    const bool fadingGround = b.nearFading || !b.leaving.empty()
        || std::any_of(b.far.begin(), b.far.end(), [](const auto& entry) { return entry.second.samplesFarFade; });
    auto drawGeometry = [&b, fadingGround, localEye, origin, cell, viewProj, visible, cascades,
                         forward = camera.forward(), lodTint, cloudSeconds](VkCommandBuffer commands, int phase,
                                                           const std::function<void()>& begin = [] {}) {
        const bool alpha = phase >= 0, backup = phase == kGroundBackup, glass = phase == Backend::kCabinGlassPhase;
        vk::DrawUniforms uniforms{};
        uniforms.uSceneSize = b.size;
        uniforms.uInvViewProj = glm::inverse(viewProj);
        uniforms.uCameraPos = localEye;
        if (b.counterLamp) counterLight(uniforms,b.counterLamp->at-origin,b.counterLamp->front,b.counterLamp->lip);
        else showroomLight(uniforms,b.showrooms,origin);
        if (!alpha && !backup) b.timestamp(commands, Renderer::kGpuScene, false);
        if (backup) b.timestamp(commands, Renderer::kGpuGroundBackup, false);
        const auto& pipeline = backup ? b.groundBackupPipeline :
            alpha ? b.alphaMesh : b.pipeline;
        pipeline->bind(commands, appSceneTarget().extent());
        uniforms.uAlphaPass = alpha;
        uniforms.uAlphaPhase = phase;
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, b.bindings->layout(),
                                0, 1, &b.shadowSet, 0, nullptr);
        uniforms.uViewProj = viewProj;
        glm::mat4 bias(1.0f);
        bias[0][0] = bias[1][1] = 0.5f;
        bias[3][0] = bias[3][1] = 0.5f;
        for (int i = 0; i < shadow::kCascades; ++i) {
            uniforms.uShadowMatrix[i].value = bias * cascades[i].viewProj;
            uniforms.uShadowTexel[i].value = cascades[i].texelWorld;
            uniforms.uShadowFar[i].value = shadow::kSplits[i + 1];
        }
        uniforms.uCameraForward = forward;
        uniforms.uForestTone = b.forestTone(); uniforms.uPineTone = b.treeLook.pineTone();
        uniforms.uRenderOrigin = {float(origin.x), float(origin.z)};
        uniforms.uDrawDistanceScale = b.vegetationScale;
        uniforms.uParkAtlasLayers = b.parkLayers;
        for (std::size_t level = 0; level < b.farOrigins.size(); ++level)
            uniforms.uFarTileOrigins[level].value = b.farOrigins[level];
        for (std::size_t i = 0; i < b.irradiance.size(); ++i)
            uniforms.uSkySH[i].value = b.irradiance[i];
        uniforms.uDebugOff = b.debugOff;
        uniforms.uModel = glm::mat4(1.0f);
        uniforms.uTime = b.light.light; uniforms.uCloudTime = float(cloudSeconds);
        uniforms.uFireTime = b.fireTime;
        uniforms.uEye = localEye;
        uniforms.uMaterial = -1;
        b.writeFenceHoles(uniforms,origin);
        uniforms.uHeadlightCars = int(b.headlights.size());
        for (std::size_t i = 0; i < b.headlights.size(); ++i) {
            uniforms.uHeadlightPosition[i].value = {glm::vec3(b.headlights[i].origin - origin), b.headlights[i].halfWidth};
            uniforms.uHeadlightDirection[i].value = {b.headlights[i].forward, 0.0f};
        }
        const auto drawMeshes = [&](const auto& meshes, int transitionSide) {
            for (const auto& [key, item] : meshes) {
                if (item.mesh->count() == 0) continue;
                const bool distant = transitionSide < 0;
                const bool fading = distant ? (phase <= 1 && item.samplesFarFade) || item.samplesNearFade : item.fadeStart.has_value();
                if (alpha && (distant ? phase != 0 && !fading : phase != transitionSide)) continue;
                const bool pair = !distant && item.fadeStart && b.cells.contains(key) && b.leaving.contains(key);
                uniforms.uTerrainMorph = pair ? b.terrainMorph(key,item,transitionSide==1,&uniforms.uTerrainShadowDelta) : -1.f;
                const auto first = !alpha ? (uniforms.uTerrainMorph < -1.f ? item.mesh->groundCount() : 0u)
                    : fading && !pair ? item.mesh->surfaceCount() : item.mesh->translucentOffset();
                const auto end = backup ? item.mesh->groundCount() : item.mesh->count();
                if (first >= end) continue;
                uniforms.uOffset = glm::vec3(item.origin - origin);
                const auto bounds=item.bounds.offset(uniforms.uOffset);
                if (!cull::visible(visible,bounds) || b.street.hiddenCell(bounds,uniforms.uTerrainMorph)) continue;
                uniforms.uTint = lodTint ? kLodTint[std::clamp(item.lod, 0, 2)] : glm::vec3(1);
                if (transitionSide < 0) {
                    uniforms.uFarTileLevel = item.lod;
                    uniforms.uFarMask.z = item.lod + 1;
                }
                uniforms.uTransitionSide = item.fadeStart ? transitionSide : -1;
                uniforms.uCellLodPair = pair;
                uniforms.uSkipGround = transitionSide == 1 && !pair && !item.retiring;
                float weight = item.fadeStart ? float(std::clamp((b.now - *item.fadeStart) / b.kFadeSeconds, 0.0, 1.0))
                                              : 1.0f;
                if (uniforms.uCellLodPair) weight = glm::smoothstep(0.f, 1.f, weight);
                if (item.replacesFar && transitionSide == 0) weight = std::floor(weight * 255.0f) / 255.0f;
                uniforms.uFieldProxyWeight = !distant && !pair && item.retiring ? weight :
                    item.replacesFar && transitionSide == 0 && !pair ? 1.0f - weight : 0.0f;
                uniforms.uCellOpacity = distant ? 1.0f : transitionSide == 1 ? 1.0f - weight : weight;
                b.bindings->bindScene(commands, uniforms);
                begin();
                b.drawCell(commands,item,visible,uniforms.uOffset,localEye,first,end,!alpha && !backup);
            }
        };
        if (!backup && !glass) {
            if (b.interiorPlan) interiorOpenings(uniforms, *b.interiorPlan, origin, b.reception, b.interiorDetail, b.lobbyVisibility);
            drawMeshes(b.cells, 0);
            drawMeshes(b.leaving, 1);
            uniforms.uOpeningCount = 0;
        }
        uniforms.uFarMask = {b.coverageOrigin - glm::ivec2(cell.x, cell.z), 1};
        if (!glass && (!backup || fadingGround)) drawMeshes(b.far, -1);
        if (backup) {
            if (b.showPreview) {
                const auto p=b.preview.centre;
                uniforms.uOffset=glm::vec3(glm::dvec3(p.x,0,p.y)-origin);
                uniforms.uFarMask.z=0;
                uniforms.uGroundBackup=true;
                uniforms.uTint=glm::vec3(1);
                b.bindings->bindScene(commands,uniforms);
                b.previewMesh->draw(commands,0,b.previewMesh->count());
            }
            b.timestamp(commands, Renderer::kGpuGroundBackup, true);
            return;
        }
        uniforms.uFarMask.z = 0;
        uniforms.uCellLodPair = false;
        uniforms.uTerrainMorph = -1.f;
        uniforms.uFarTileLevel = -1;
        uniforms.uCellOpacity = 1.0f;
        uniforms.uTransitionSide = -1;
        const auto drawActor = [&](const Backend::ActorDraw& actor) {
            const auto first = alpha ? actor.mesh->translucentOffset() : 0u;
            if (first == actor.mesh->count()) return;
            uniforms.uOffset = glm::vec3(actor.origin - origin);
            if (!actor.visibleIn(visible, uniforms.uOffset)) return;
            uniforms.uModel = actor.transform;
            uniforms.uTint = actor.tint;
            uniforms.uBurnAge = actor.burnAge;
            uniforms.uTintCarPaintOnly = actor.carPaintOnly;
            uniforms.uCabinGlass = actor.cabinGlass;
            b.bindings->bindScene(commands, uniforms);
            begin();
            actor.mesh->draw(commands, first, actor.mesh->count() - first);
            if (!alpha) b.stats.triangles[0] += actor.mesh->count() / 3;
        };
        uniforms.uMoving = true;
        for (const auto& actor : b.actors)
            if (phase <= 0 || (glass && actor.cabinGlass)) drawActor(actor);
        if (glass) return;
        uniforms.uMoving = false;
        if (phase <= 0) {
            for (const auto& actor : b.fences) drawActor(actor);
            if (b.interior) drawActor(*b.interior);
        }
        uniforms.uModel = glm::mat4(1.0f);
        uniforms.uTint = glm::vec3(1);
        uniforms.uBurnAge = -1.f;
        uniforms.uTintCarPaintOnly = uniforms.uCabinGlass = false;
        if (!alpha) {
            b.skinPipeline->bind(commands, appSceneTarget().extent());
            b.drawCharacters(commands, visible, origin, uniforms, false);
        }
        b.drawVegetation(commands, visible, localEye, origin, uniforms, phase, begin);
        if (!alpha) {
            b.skyPipeline->bind(commands, appSceneTarget().extent());
            b.bindings->bindScene(commands, uniforms);
            vkCmdDraw(commands, 3, 1, 0, 0);
            b.timestamp(commands, Renderer::kGpuScene, true);
        }
    };
    std::function<void(VkCommandBuffer)> drawBackup;
    if (fadingGround || b.showPreview) drawBackup = [drawGeometry](VkCommandBuffer commands) { drawGeometry(commands, kGroundBackup); };
    queueScene([drawGeometry](VkCommandBuffer commands) { drawGeometry(commands, -1); },
       b.health, b.fade, std::move(prepare), std::move(drawBackup),
       [&b, viewProj, projection, effectsViewProj, localEye, origin, cloudSeconds, right = camera.right(),
        up = glm::cross(camera.right(), camera.forward()), far = camera.far()](VkCommandBuffer commands) {
           b.timestamp(commands, Renderer::kGpuOverlay, false);
           b.drawAlphaComposite(commands, projection);
           b.drawOcean(commands, viewProj, localEye, {origin.x, origin.z}, cloudSeconds);
           b.drawEffects(commands, effectsViewProj, right, up, localEye, far, false);
           b.drawClouds(commands, glm::inverse(viewProj), localEye);
           b.drawEffects(commands, effectsViewProj, right, up, localEye, far, true);
           b.drawPrecipitation(commands, effectsViewProj, right, up, origin + glm::dvec3(localEye), cloudSeconds);
           b.timestamp(commands, Renderer::kGpuOverlay, true);
       },
       [&b, drawGeometry, viewProj, localEye, origin, cloudSeconds](VkCommandBuffer commands) {
           b.prepareCoast(commands);
           b.timestamp(commands, Renderer::kGpuAlphaLayers, false);
           for (std::size_t phase = 0; phase < b.alphaTargets.size(); ++phase) {
               b.alphaNeedsClear[phase] = b.alphaTargets[phase]->recordSparse(commands, b.alphaNeedsClear[phase],
                   [&](const std::function<void()>& begin) { drawGeometry(commands, int(phase), begin); });
           }
           b.timestamp(commands, Renderer::kGpuAlphaLayers, true);
           b.renderCloudTargets(commands, glm::inverse(viewProj), localEye,
                                {float(origin.x), float(origin.z)}, float(cloudSeconds));
       }, [&b](VkCommandBuffer commands, bool end) { b.timestamp(commands, Renderer::kGpuOutput, end); });
}
void Renderer::collectGpuTimes() { backend_->collectGpuTimes(); }
glm::ivec2 Renderer::sceneSize() const { return backend_->size; }
const Renderer::Stats& Renderer::stats() const { return backend_->stats; }
const TreeDetail& Renderer::treeDetail() const { return backend_->trees; }
float Renderer::drawDistanceScale() const { return backend_->distanceScale; }
bool Renderer::busy() const { return !backend_->pending.empty(); }
bool Renderer::fadingCells() const { return backend_->nearFading || !backend_->leaving.empty(); }
void Renderer::setHealthGrade(float health, float fade) { backend_->health = health; backend_->fade = fade; }
void Renderer::setFacades(const std::vector<fire::FacadeLight>& patches) { backend_->facades=patches; }
void Renderer::setDaylight(const dayclock::Light& light) { backend_->light = light; }

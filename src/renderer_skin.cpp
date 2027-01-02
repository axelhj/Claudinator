#include "renderer_backend.hpp"

#include "app_window.hpp"
#include "horse.hpp"
#include "vulkan_draw.hpp"

void Renderer::Backend::CharacterModel::upload(int jointCount) {
    std::vector<Vertex> vertices;
    vertices.reserve(source.size());
    for (const auto& vertex : source)
        vertices.push_back({vertex.pos, vertex.normal, vertex.uv, vertex.color,
                            std::uint32_t(vertex.material), vertex.windowId});
    auto packed = pack::indexed(vertices);
    std::vector<SkinInfluence> skin(packed.vertices.size());
    std::vector<bool> assigned(packed.vertices.size());
    for (std::size_t i = 0; i < source.size(); ++i) {
        SkinInfluence influence{source[i].joints, source[i].weights};
        for (int j = 0; j < 4; ++j) {
            if (influence.weights[j] > 0.0f && influence.joints[j] < jointCount) continue;
            influence.joints[j] = 0;
            influence.weights[j] = 0.0f;
        }
        auto& index = packed.indices[i];
        if (!assigned[index]) {
            assigned[index] = true;
            skin[index] = influence;
        } else if (skin[index] != influence) {
            const auto vertex = packed.vertices[index];
            index = std::uint32_t(packed.vertices.size());
            packed.vertices.push_back(vertex);
            skin.push_back(influence);
        }
    }
    packed.opaqueIndices = packed.indices.size();
    const auto& context = appGraphicsContext();
    if (!skin.empty()) {
        const auto data = std::as_bytes(std::span(skin));
        influences = vk::UploadBuffer::create(context, data.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        influences->write(data);
    }
    mesh = vk::PackedMesh::create(context, packed);
    std::vector<anim::SkinVertex>().swap(source);
}

void Renderer::initCharacters(const std::vector<anim::Rig>& variants,
                              const std::vector<std::vector<anim::SkinVertex>>& close,
                              const std::vector<anim::SkinVertex>& extra, int joints,
                              const std::function<void()>&) {
    auto& b = *backend_;
    const auto fill = [&](auto& models, const auto& sources, auto&& vertices) {
        models.clear();
        models.resize(sources.size());
        for (std::size_t i = 0; i < sources.size(); ++i) {
            models[i].source = vertices(sources[i]);
            models[i].source.insert(models[i].source.end(), extra.begin(), extra.end());
        }
    };
    fill(b.characterModels, variants, [](const auto& rig) -> const auto& { return rig.vertices; });
    fill(b.closeCharacterModels, close, [](const auto& vertices) -> const auto& { return vertices; });
    b.characters.clear();
    b.characterJoints = joints;
}

void Renderer::setCharacters(const std::vector<int>& variants, const std::vector<glm::dvec3>& origins,
                             const std::vector<glm::mat4>& joints, glm::dvec3 eye,
                             const horse::Pair* horses,double seconds) {
    auto& b = *backend_;
    b.characters.clear();
    if (b.characterJoints <= 0) return;
    const auto stride = std::size_t(b.characterJoints);
    for (std::size_t i = 0; i < std::min({variants.size(), origins.size(), joints.size() / stride}); ++i) {
        const auto variant = std::size_t(variants[i]);
        const auto distance = glm::distance(eye, origins[i]);
        if (variant >= b.characterModels.size() || distance > 200.0) continue;
        auto& model = distance < kCloseRange && variant < b.closeCharacterModels.size()
            ? b.closeCharacterModels[variant] : b.characterModels[variant];
        if (!model.mesh) model.upload(b.characterJoints);
        if (model.mesh->count()) b.characters.push_back({&model, origins[i], int(i * stride)});
    }
    std::array<glm::mat4,2*horse::Count> extra;
    unsigned added=0;
    if (horses) for (const auto& trail:horses->trails) {
        if (!trail.visible(eye)) continue;
        auto& model=b.horseModels[trail.giant ? 1 : 0];
        if (!model.mesh) {
            model.source=horse::model(trail.giant);
            model.upload(horse::Count);
        }
        const auto pose=trail.pose(horses->plan,seconds);
        b.characters.push_back({&model,pose.origin,int(joints.size()+added),float(1.15*trail.size())});
        std::copy(pose.joints.begin(),pose.joints.end(),extra.begin()+added);
        added+=horse::Count;
    }
    if (b.characters.empty()) return;
    const auto data = std::as_bytes(std::span(joints));
    const auto bytes=data.size()+sizeof(glm::mat4)*added;
    if (!b.skinJoints || b.skinJoints->view().size() < bytes) {
        b.skinJoints = vk::UploadBuffer::create(appGraphicsContext(), bytes * 2, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        b.bindings->setSkinJoints(b.skinJoints.get());
    }
    b.skinJoints->write(data);
    if (added) b.skinJoints->write(std::as_bytes(std::span(extra).first(added)),data.size());
}

void Renderer::Backend::drawCharacters(VkCommandBuffer commands, const cull::Frustum& frustum,
                                      glm::dvec3 origin, vk::DrawUniforms& uniforms, bool shadowPass) {
    uniforms.uJointCount = characterJoints;
    for (const auto& character : characters) {
        uniforms.uOffset = glm::vec3(character.origin - origin);
        const cull::Aabb bounds{uniforms.uOffset-character.radius,uniforms.uOffset+character.radius};
        if (!cull::visible(frustum, bounds)) continue;
        uniforms.uSkinBase = character.jointBase;
        bindings->bindScene(commands, uniforms);
        const auto buffer = character.model->influences->handle();
        constexpr VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(commands, kSkinBinding.binding, 1, &buffer, &offset);
        const auto& mesh = *character.model->mesh;
        mesh.draw(commands, 0, mesh.count());
        if (!shadowPass) stats.triangles[0] += mesh.count() / 3;
    }
    uniforms.uSkinBase = -1;
}

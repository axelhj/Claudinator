                                                                                                      
#include "renderer.hpp"

#include "gen/car.hpp"
#include "mesh.hpp"
#include "gen/fence.hpp"
#include "gen/shapes.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <glm/gtc/type_ptr.hpp>
#include <cstddef>
#include <vector>

namespace {
constexpr int kCarJoints = 8;                                                                
}

void Renderer::initCharacters(const std::vector<anim::Rig>& variants, const std::vector<std::vector<anim::SkinVertex>>& close,
                              const std::vector<anim::SkinVertex>& extra, int joints, const std::function<void()>& pump) {
    characterVariants_ = variants.size();
    characters_ = std::vector<Skinned>(variants.size() * 2);
    characterJoints_ = joints;
    for (std::size_t i = 0; i < characters_.size(); ++i) {
        const std::size_t k = i % variants.size();
        std::vector<anim::SkinVertex> v = i < variants.size() || k >= close.size() ? variants[k].vertices : close[k];
        v.insert(v.end(), extra.begin(), extra.end());
        characters_[i].init(v, joints);
        if (pump && i % 4 == 3) pump();
    }
}

void Renderer::setCharacters(const std::vector<int>& variants, const std::vector<glm::dvec3>& origins,
                             const std::vector<glm::mat4>& joints, glm::dvec3 eye) {
    std::vector<std::vector<glm::dvec3>> feet(characters_.size());
    std::vector<std::vector<glm::mat4>> mats(characters_.size());
    const std::size_t n = std::size_t(characterJoints_);
    for (std::size_t i = 0; i < variants.size(); ++i) {
        std::size_t v = std::size_t(variants[i]);
        if (v >= characterVariants_ || (i + 1) * n > joints.size()) continue;
        if (glm::distance(origins[i], eye) < kCloseRange) v += characterVariants_;                      
        feet[v].push_back(origins[i]);
        mats[v].insert(mats[v].end(), joints.begin() + std::ptrdiff_t(i * n), joints.begin() + std::ptrdiff_t((i + 1) * n));
    }
    for (std::size_t v = 0; v < characters_.size(); ++v) characters_[v].set(std::move(feet[v]), std::move(mats[v]));
}

void Renderer::setVehicles(const std::vector<VehicleDraw>& vehicles, const std::vector<AircraftDraw>& aircraft,
                           const std::vector<TrainDraw>& trains, const std::vector<BoatDraw>& boats,
                           const std::vector<weapons::Draw>& items, const std::vector<weapons::Table>& tables) {
    struct Batch {
        std::vector<glm::dvec3> origins;
        std::vector<glm::mat4> joints;
    };
    std::map<std::uint64_t, Batch> batches;
    for (const VehicleDraw& d : vehicles) {
        const glm::uvec3 c(glm::clamp(d.paint, 0.0f, 1.0f) * 255.0f + 0.5f);
                                                                                                     
        const bool cabin = !d.burnt && glm::distance(d.origin, worldEye_) < double(gen::kPlantNear);
        const std::uint64_t key = std::uint64_t(cabin) << 41 | std::uint64_t(d.burnt) << 40 | std::uint64_t(d.model) << 24 | c.r << 16 | c.g << 8 | c.b;
        Skinned& s = vehicles_[key];
        if (!s.ready()) {                                                                              
            std::vector<anim::SkinVertex> v;
            const auto add = [&](const std::vector<Vertex>& mesh, int joint) {
                for (const Vertex& x : mesh) {
                    anim::SkinVertex sv;
                    sv.pos = x.pos;
                    sv.normal = x.normal;
                    sv.material = Material(x.material);
                    sv.color = sv.material == Material::CarPaint ? x.color * glm::vec3(c) / 255.0f : x.color;
                    if (d.burnt) {                                                                     
                        const float rust = 0.5f + 0.5f * std::sin(x.pos.x * 5.1f + x.pos.z * 3.7f + x.pos.y * 4.3f);
                        sv.color = glm::mix(glm::vec3(0.07f, 0.065f, 0.06f), glm::vec3(0.3f, 0.13f, 0.06f), rust * rust * 0.8f);
                        if (sv.material == Material::Glass || sv.material == Material::CarGlass) sv.color = glm::vec3(0.02f);
                        sv.material = Material::Rubber;
                    }
                    sv.joints = glm::u8vec4(std::uint8_t(joint), 0, 0, 0);
                    v.push_back(sv);
                }
            };
            const gen::CarParts parts = gen::carParts(d.model, cabin);
            add(parts.body, 0);
            const std::vector<Vertex> wheel = gen::carWheel(d.model);
            for (int w = 1; w <= 4; ++w) add(wheel, w);
            add(parts.steering, 5);
            add(parts.doors[0], 6);
            add(parts.doors[1], 7);
            s.init(v, kCarJoints);
        }
        Batch& b = batches[key];
        b.origins.push_back(d.origin);
        const glm::mat4 body = sprungBody(d.joints[0], d.sway);
        b.joints.push_back(body);
        b.joints.insert(b.joints.end(), d.joints.begin() + 1, d.joints.end());
        b.joints.push_back(body * gen::carSteeringFrame(d.model, d.steer));
        for (int side = 0; side < 2; ++side) b.joints.push_back(body * gen::carDoorFrame(d.model, side, d.doors[std::size_t(side)]));
    }
                                                                                           
    for (const AircraftDraw& d : aircraft) {
        const std::uint64_t key = 1ull << 48 | std::uint64_t(d.burnt) << 40 | std::uint64_t(d.craft);
        Skinned& s = vehicles_[key];
        if (!s.ready()) {
            std::vector<anim::SkinVertex> v;
            const auto add = [&](const std::vector<Vertex>& mesh, int joint) {
                for (const Vertex& x : mesh) {
                    anim::SkinVertex sv;
                    sv.pos = x.pos, sv.normal = x.normal, sv.color = x.color;
                    sv.material = Material(x.material);
                    if (d.burnt) sv.color = glm::vec3(0.06f), sv.material = Material::Rubber;            
                    sv.joints = glm::u8vec4(std::uint8_t(joint), 0, 0, 0);
                    v.push_back(sv);
                }
            };
            add(gen::craftBody(d.craft), 0);
            add(gen::craftProp(d.craft), 1);
            add(gen::craftGear(d.craft), 2);
            if (d.craft != gen::Craft::Heli) {
                const auto spec = gen::craftSpec(d.craft);
                for (int i = 0; i < gen::kCraftWheels; ++i) add(gen::craftTyre(gen::craftWheel(spec, i)), 3 + i);
            }
            s.init(v, int(d.joints.size()));
        }
        Batch& b = batches[key];
        b.origins.push_back(d.origin);
        b.joints.insert(b.joints.end(), d.joints.begin(), d.joints.end());
    }
                                                                                                  
    constexpr std::uint64_t kTrainKey = 2ull << 48;
    for (const TrainDraw& d : trains) {
        Skinned& s = vehicles_[kTrainKey];
        if (!s.ready()) {
            std::vector<anim::SkinVertex> v;
            const std::vector<Vertex> head = gen::trainHead(), plain = gen::trainCar(false), pan = gen::trainCar(true);
            for (int c = 0; c < gen::kTrainCars; ++c) {
                const std::vector<Vertex>& mesh = c == 0 || c == gen::kTrainCars - 1 ? head : c == 2 || c == 5 ? pan : plain;
                for (const Vertex& x : mesh) {
                    anim::SkinVertex sv;
                    sv.pos = x.pos, sv.normal = x.normal, sv.color = x.color;
                    sv.material = Material(x.material);
                    sv.joints = glm::u8vec4(std::uint8_t(c), 0, 0, 0);
                    v.push_back(sv);
                }
            }
            s.init(v, gen::kTrainCars);
        }
        Batch& b = batches[kTrainKey];
        b.origins.push_back(d.origin);
        b.joints.insert(b.joints.end(), d.joints.begin(), d.joints.end());
    }
    for (const BoatDraw& d : boats) {
        const double distance = glm::distance(d.origin, worldEye_);
        const int lod = distance < 120.0 ? 0 : distance < 350.0 ? 1 : 2;
        const std::uint64_t key = 3ull << 48 | std::uint64_t(lod) << 44 | std::uint64_t(d.kind) << 40 | (d.seed & 0xFFFFFFFFFFull);
        Skinned& s = vehicles_[key];
        if (!s.ready()) {
            std::vector<Vertex> source;
            MeshBuilder mesh(source);
            gen::addBoat(mesh, d.kind, d.seed, lod);
            std::vector<anim::SkinVertex> vertices;
            vertices.reserve(source.size());
            for (const Vertex& x : source) {
                anim::SkinVertex v;
                v.pos = x.pos, v.normal = x.normal, v.uv = x.uv, v.color = x.color;
                v.material = Material(x.material);
                if (d.kind == gen::BoatKind::Sail && v.material == Material::Cloth) v.joints = glm::u8vec4(1, 0, 0, 0);
                vertices.push_back(v);
            }
            s.init(vertices, d.kind == gen::BoatKind::Sail ? 2 : 1);
        }
        Batch& b = batches[key];
        b.origins.push_back(d.origin);
        b.joints.push_back(d.rotation);
        if (d.kind == gen::BoatKind::Sail) {
            const glm::vec3 mast(0.0f, 0.0f, 0.78f);
            const auto trim = glm::rotate(glm::translate(glm::mat4(1.0f), mast), d.sailAngle, glm::vec3(0, 1, 0));
            b.joints.push_back(d.rotation * glm::translate(trim, -mast));
        }
    }
    for (const auto& table : tables) {
        if (glm::distance(table.base, worldEye_) >= 250.0) continue;
        constexpr std::uint64_t key = 5ull << 48;
        auto& skin = vehicles_[key];
        if (!skin.ready()) {
            std::vector<Vertex> source;
            MeshBuilder mesh(source);
            for (std::size_t i = 0; i < weapons::kTableParts.size(); ++i) {
                const auto& part = weapons::kTableParts[i];
                mesh.surface = i == 0 ? Surface{Material::Bark, {0.72f, 0.53f, 0.35f}} :
                                        Surface{Material::TrimPaint, {0.19f, 0.24f, 0.20f}};
                mesh.box(part.centre, part.half);
            }
            std::vector<anim::SkinVertex> vertices;
            for (const Vertex& x : source) {
                anim::SkinVertex v;
                v.pos = x.pos, v.normal = x.normal, v.uv = x.uv, v.color = x.color;
                v.material = Material(x.material);
                vertices.push_back(v);
            }
            skin.init(vertices, 1);
        }
        Batch& batch = batches[key];
        batch.origins.push_back(table.base);
        batch.joints.push_back(glm::rotate(glm::mat4(1), table.yaw, glm::vec3(0, 1, 0)));
    }
    for (const auto& d : items) {
        const auto key = 4ull << 48 | std::uint64_t(d.id);
        auto& skin = vehicles_[key];
        const bool rotary = d.id == weapons::Id::Rotary;
        if (!skin.ready()) {
            using weapons::Id;
            std::vector<Vertex> source;
            MeshBuilder mesh(source);
            const auto& spec = weapons::spec(d.id);
            mesh.surface = {Material::Rubber, glm::vec3(.18f)};
            if (d.id == Id::Knife) mesh.box({0, 0, .012f}, {.018f, .023f, .087f});
            else mesh.box({0, -.052f, .01f}, {.024f, .063f, .029f});
            if (rotary) {
                mesh.box({0, -.02f, .066f}, {.13f, .105f, .232f});
                const Surface steel{Material::Aluminum, {.27f, .30f, .29f}};
                gen::tube(source, {{-.43f, 0, .114f, .114f}, {-.12f, 0, .114f, .114f}}, steel, 10);
                mesh.box({0.096f, -.08f, .09f}, {.031f, .14f, .13f});
            } else if (spec.heavy) {
                mesh.box({0, -.043f, .13f}, {.046f, .056f, .15f});
                mesh.box({0, -.04f, -.19f}, {.039f, .05f, .06f});
            }
            const float length = d.id == Id::Rocket ? .42f : spec.heavy ? .32f : spec.group == 3 ? .2f : .115f;
            const float width = d.id == Id::Rocket ? .08f : spec.heavy ? .051f : .022f;
            mesh.surface = {Material::Aluminum, glm::vec3(d.id == Id::Knife ? .8f : .31f)};
            if (d.id == Id::Knife) {
                mesh.box({0, 0, -.084f}, {.017f, .038f, .012f});
                mesh.box({0, .008f, -.182f}, {.008f, .032f, .086f}, kNoBack);
                const glm::vec3 corners[] = {{-.008f, -.024f, -.268f}, {.008f, -.024f, -.268f},
                                             {.008f, .040f, -.268f}, {-.008f, .040f, -.268f}};
                for (int i = 0; i < 4; ++i)
                    mesh.tri(corners[(i + 1) % 4], corners[i], {0, .027f, -.34f}, {0, 0}, {1, 0}, {.5f, 1});
            } else if (!rotary && d.id != Id::Flame) mesh.box({0, .027f, -length * .7f}, {width, .035f, length});
            if (d.id == Id::Flame) {
                const Surface steel{Material::Aluminum, {.30f, .27f, .23f}};
                gen::tube(source, {{-1.10f, .025f, .052f, .052f}, {-.98f, .025f, .052f, .052f},
                                   {-.92f, .025f, .033f, .033f}, {-.14f, .025f, .033f, .033f}}, steel, 10);
                const Surface tank{Material::TrimPaint, {.57f, .25f, .07f}};
                gen::tube(source, {{-.73f, -.09f, .054f, .040f}, {-.68f, -.09f, .095f, .074f},
                                   {-.11f, -.09f, .095f, .074f}, {-.06f, -.09f, .054f, .040f}}, tank, 10);
            }
            const std::size_t bodyVertices = source.size();
            if (rotary) {
                const Surface barrel{Material::Aluminum, {.38f, .41f, .40f}};
                gen::tube(source, {{-1.05f, 0, .115f, .115f}, {-.98f, 0, .115f, .115f}}, barrel, 12);
                gen::tube(source, {{-.51f, 0, .10f, .10f}, {-.46f, 0, .10f, .10f}}, barrel, 12);
                for (int i = 0; i < 6; ++i) {
                    const float a = float(i) * 1.04719755f;
                    const float x = .085f * std::cos(a), y = .085f * std::sin(a);
                    gen::tube(source, {{-1.17f, y, .024f, .024f, x}, {-.41f, y, .024f, .024f, x}}, barrel, 8);
                }
            }
            std::vector<anim::SkinVertex> vertices;
            for (std::size_t i = 0; i < source.size(); ++i) {
                const Vertex& x = source[i];
                anim::SkinVertex v;
                v.pos = x.pos, v.normal = x.normal, v.uv = x.uv, v.color = x.color;
                v.material = Material(x.material);
                if (i >= bodyVertices) v.joints = glm::u8vec4(1, 0, 0, 0);
                vertices.push_back(v);
            }
            skin.init(vertices, rotary ? 2 : 1);
        }
        auto& batch = batches[key];
        batch.origins.push_back(d.at);
        batch.joints.push_back(d.pose);
        if (rotary) batch.joints.push_back(glm::rotate(d.pose, d.barrel, glm::vec3(0, 0, 1)));
    }
    for (auto& [key, s] : vehicles_) {
        const auto it = batches.find(key);
        if (it == batches.end()) s.set({}, {});
        else s.set(std::move(it->second.origins), std::move(it->second.joints));
    }
}

void Renderer::setFences(const std::vector<phys::FenceDraw>& panels, const std::vector<phys::FenceHole>& holes) {
    struct Batch {
        std::vector<glm::dvec3> origins;
        std::vector<glm::mat4> joints;
    };
    std::map<std::uint64_t, Batch> batches;
    for (const phys::FenceDraw& d : panels) {
        const glm::uvec3 c(glm::clamp(d.color, 0.0f, 1.0f) * 255.0f + 0.5f);
        const std::uint64_t cm = std::uint64_t(std::lround(d.length * 20.0f)) & 0xFFF;               
        const std::uint64_t key = std::uint64_t(d.windowId) << 36 | cm << 24 | c.r << 16 | c.g << 8 | c.b;
        Skinned& s = fences_[key];
        if (!s.ready()) {
            std::vector<anim::SkinVertex> v;
            for (const Vertex& x : gen::fencePanelMesh(d.length, d.height, d.windowId, d.color)) {
                anim::SkinVertex sv;
                sv.pos = x.pos, sv.normal = x.normal, sv.uv = x.uv, sv.color = x.color;
                sv.material = Material(x.material), sv.windowId = x.windowId | 0x80000000u;                       
                v.push_back(sv);
            }
            s.init(v, 1);
        }
        Batch& b = batches[key];
        b.origins.push_back(d.origin);
        b.joints.push_back(d.rot);
    }
    for (auto& [key, s] : fences_) {
        const auto it = batches.find(key);
        if (it == batches.end()) s.set({}, {});
        else s.set(std::move(it->second.origins), std::move(it->second.joints));
    }
    fenceHoles_ = holes;
    if (fenceHoles_.size() > kFenceHoles) fenceHoles_.resize(kFenceHoles);                       
}

void Renderer::setInterior(const gen::InteriorPlan* plan, int detail) {
    if (!plan) {
        if (interior_) {
            interior_.reset();
            interiorMesh_ = Skinned{};
        }
        return;
    }
    if (interior_ && interior_->seed == plan->seed && interior_->origin == plan->origin && detail == interiorDetail_) return;
    interior_ = *plan;
    interiorDetail_ = detail;
    const auto shell = gen::interiorShell(*plan, detail);
    std::vector<anim::SkinVertex> vertices;
    vertices.reserve(shell.mesh.size());
    for (const Vertex& x : shell.mesh) {
        anim::SkinVertex v;
        v.pos = x.pos;
        v.normal = x.normal;
        v.uv = x.uv;
        v.color = x.color;
        v.material = Material(x.material);
        v.windowId = x.windowId;
        vertices.push_back(v);
    }
    const float yaw = std::atan2(plan->front.x, plan->front.y);
    interiorMesh_ = Skinned{};
    interiorMesh_.init(vertices, 1);
    interiorMesh_.set({plan->origin}, {glm::rotate(glm::mat4(1), yaw, glm::vec3(0, 1, 0))});
}

void Renderer::interiorDoor(const gl::Program& program, glm::dvec3 renderOrigin, bool open) const {
    if (!interior_) return;
    const auto& p = *interior_;
    const glm::vec3 at(p.world(p.door) - renderOrigin);
    const auto loc = glGetUniformLocation(program.get(), "uInteriorDoor");
    glUniform4f(loc, at.x, at.y, at.z, open ? p.aperture.x : 0.0f);
    if (open) glUniform4f(glGetUniformLocation(program.get(), "uInteriorPlane"),
                          p.front.x, p.front.y, p.aperture.y, p.aperture.z);
}

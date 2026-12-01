// Renderer: the people, the moving cars and knocked fence panels (skinned draws), set once per frame.
#include "renderer.hpp"

#include "gen/car.hpp"
#include "mesh.hpp"
#include "gen/fence.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace {
constexpr int kCarJoints = 8;  // VehicleDraw's 5, the steering wheel and the two front doors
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
        if (glm::distance(origins[i], eye) < kCloseRange) v += characterVariants_;  // the close-up body
        feet[v].push_back(origins[i]);
        mats[v].insert(mats[v].end(), joints.begin() + std::ptrdiff_t(i * n), joints.begin() + std::ptrdiff_t((i + 1) * n));
    }
    for (std::size_t v = 0; v < characters_.size(); ++v) characters_[v].set(std::move(feet[v]), std::move(mats[v]));
}

void Renderer::setVehicles(const std::vector<VehicleDraw>& vehicles, const std::vector<AircraftDraw>& aircraft,
                           const std::vector<TrainDraw>& trains, const std::vector<BoatDraw>& boats) {
    struct Batch {
        std::vector<glm::dvec3> origins;
        std::vector<glm::mat4> joints;
    };
    std::map<std::uint64_t, Batch> batches;
    for (const VehicleDraw& d : vehicles) {
        const glm::uvec3 c(glm::clamp(d.paint, 0.0f, 1.0f) * 255.0f + 0.5f);
        // Near by (as parked cars at LOD 0) the cabin behind see-through glass; further, dark glass.
        const bool cabin = !d.burnt && glm::distance(d.origin, worldEye_) < double(gen::kPlantNear);
        const std::uint64_t key = std::uint64_t(cabin) << 41 | std::uint64_t(d.burnt) << 40 | std::uint64_t(d.model) << 24 | c.r << 16 | c.g << 8 | c.b;
        Skinned& s = vehicles_[key];
        if (!s.ready()) {  // body on joint 0, the wheels on 1..4, the steering wheel 5, the doors 6, 7
            std::vector<anim::SkinVertex> v;
            const auto add = [&](const std::vector<Vertex>& mesh, int joint) {
                for (const Vertex& x : mesh) {
                    anim::SkinVertex sv;
                    sv.pos = x.pos;
                    sv.normal = x.normal;
                    sv.material = Material(x.material);
                    sv.color = sv.material == Material::CarPaint ? x.color * glm::vec3(c) / 255.0f : x.color;
                    if (d.burnt) {  // charred: paint burnt to a rusty black, glass gone dark, all matt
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
        b.joints.insert(b.joints.end(), d.joints.begin(), d.joints.end());
        b.joints.push_back(d.joints[0] * gen::carSteeringFrame(d.model, d.steer));
        for (int side = 0; side < 2; ++side) b.joints.push_back(d.joints[0] * gen::carDoorFrame(d.model, side, d.doors[std::size_t(side)]));
    }
    // Aircraft: the body on joint 0, the propeller on 1, the gear on 2 (gen/aircraft.hpp).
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
                    if (d.burnt) sv.color = glm::vec3(0.06f), sv.material = Material::Rubber;  // charred
                    sv.joints = glm::u8vec4(std::uint8_t(joint), 0, 0, 0);
                    v.push_back(sv);
                }
            };
            add(gen::craftBody(d.craft), 0);
            add(gen::craftProp(d.craft), 1);
            add(gen::craftGear(d.craft), 2);
            s.init(v, 3);
        }
        Batch& b = batches[key];
        b.origins.push_back(d.origin);
        b.joints.insert(b.joints.end(), d.joints.begin(), d.joints.end());
    }
    // Trains: the head car on joint 0, the middle cars (pantographs on two), the tail a head car.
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
        const std::uint64_t cm = std::uint64_t(std::lround(d.length * 20.0f)) & 0xFFF;  // 5 cm steps
        const std::uint64_t key = std::uint64_t(d.windowId) << 36 | cm << 24 | c.r << 16 | c.g << 8 | c.b;
        Skinned& s = fences_[key];
        if (!s.ready()) {
            std::vector<anim::SkinVertex> v;
            for (const Vertex& x : gen::fencePanelMesh(d.length, d.height, d.windowId, d.color)) {
                anim::SkinVertex sv;
                sv.pos = x.pos, sv.normal = x.normal, sv.uv = x.uv, sv.color = x.color;
                sv.material = Material(x.material), sv.windowId = x.windowId | 0x80000000u;  // loose (fence.glsl)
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
    if (fenceHoles_.size() > kFenceHoles) fenceHoles_.resize(kFenceHoles);  // the shader's array
}

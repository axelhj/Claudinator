#include "gen/weapon.hpp"

#include "gen/shapes.hpp"
#include "mesh.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace gen {

WeaponParts weaponParts(weapons::Id id) {
    using weapons::Id;
    WeaponParts parts;
    const bool rotary = id == Id::Rotary;
    MeshBuilder mesh(parts.body);
    const auto& spec = weapons::spec(id);
    mesh.surface = {Material::Rubber, glm::vec3(.18f)};
    if (id == Id::Knife) mesh.box({0, 0, .012f}, {.018f, .023f, .087f});
    else mesh.box({0, -.052f, .01f}, {.024f, .063f, .029f});
    if (rotary) {
        mesh.box({0, -.02f, .066f}, {.13f, .105f, .232f});
        const Surface steel{Material::Aluminum, {.27f, .30f, .29f}};
        tube(parts.body, {{-.43f, 0, .114f, .114f}, {-.12f, 0, .114f, .114f}}, steel, 10);
        mesh.box({0.096f, -.08f, .09f}, {.031f, .14f, .13f});
    } else if (spec.heavy) {
        mesh.box({0, -.043f, .13f}, {.046f, .056f, .15f});
        mesh.box({0, -.04f, -.19f}, {.039f, .05f, .06f});
    }
    const float length = id == Id::Rocket ? .42f : spec.heavy ? .32f : spec.group == 3 ? .2f : .115f;
    const float width = id == Id::Rocket ? .08f : spec.heavy ? .051f : .022f;
    mesh.surface = {Material::Aluminum, glm::vec3(id == Id::Knife ? .8f : .31f)};
    if (id == Id::Knife) {
        mesh.box({0, 0, -.084f}, {.017f, .038f, .012f});
        mesh.box({0, .008f, -.182f}, {.008f, .032f, .086f}, kNoBack);
        const glm::vec3 corners[] = {{-.008f, -.024f, -.268f}, {.008f, -.024f, -.268f},
                                     {.008f, .040f, -.268f}, {-.008f, .040f, -.268f}};
        for (int i = 0; i < 4; ++i)
            mesh.tri(corners[(i + 1) % 4], corners[i], {0, .027f, -.34f}, {0, 0}, {1, 0}, {.5f, 1});
    } else if (!rotary && id != Id::Flame) mesh.box({0, .027f, -length * .7f}, {width, .035f, length});
    if (id == Id::Flame) {
        const Surface steel{Material::Aluminum, {.30f, .27f, .23f}};
        tube(parts.body, {{-1.10f, .025f, .052f, .052f}, {-.98f, .025f, .052f, .052f},
                           {-.92f, .025f, .033f, .033f}, {-.14f, .025f, .033f, .033f}}, steel, 10);
        const Surface tank{Material::TrimPaint, {.57f, .25f, .07f}};
        tube(parts.body, {{-.73f, -.09f, .054f, .040f}, {-.68f, -.09f, .095f, .074f},
                           {-.11f, -.09f, .095f, .074f}, {-.06f, -.09f, .054f, .040f}}, tank, 10);
    }

    // The barrel cluster and both collars turn together around the local Z axis.
    if (rotary) {
        const Surface barrel{Material::Aluminum, {.38f, .41f, .40f}};
        tube(parts.barrels, {{-1.05f, 0, .115f, .115f}, {-.98f, 0, .115f, .115f}}, barrel, 12);
        tube(parts.barrels, {{-.51f, 0, .10f, .10f}, {-.46f, 0, .10f, .10f}}, barrel, 12);
        for (int i = 0; i < 6; ++i) {
            const float a = float(i) * 1.04719755f;
            const float x = .085f * std::cos(a), y = .085f * std::sin(a);
            tube(parts.barrels, {{-1.17f, y, .024f, .024f, x}, {-.41f, y, .024f, .024f, x}}, barrel, 8);
        }
    }
    return parts;
}

glm::mat4 barrelPose(const weapons::Draw& item) {
    return glm::rotate(item.pose, item.barrel, glm::vec3(0, 0, 1));
}

std::vector<Vertex> weaponTable() {
    std::vector<Vertex> source;
    MeshBuilder mesh(source);
    for (std::size_t i = 0; i < weapons::kTableParts.size(); ++i) {
        const auto& part = weapons::kTableParts[i];
        // The current bark shader adds deep tree furrows. Use finished timber for the top.
        mesh.surface = i == 0 ? Surface{Material::FloorBoards, {0.72f, 0.53f, 0.35f}} :
                                Surface{Material::TrimPaint, {0.19f, 0.24f, 0.20f}};
        mesh.box(part.centre, part.half);
    }
    return source;
}

} // namespace gen

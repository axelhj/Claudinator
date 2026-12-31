#include "gen/weapon.hpp"
#include "gen/weapon_detail.hpp"
#include "gen/parachute.hpp"

#include "gen/shapes.hpp"
#include "mesh.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace gen {

WeaponParts weaponParts(weapons::Id id, weapons::Visual visual) {
    using weapons::Id;
    WeaponParts parts;
    using V=weapons::Visual;
    if (visual==V::Canopy) { chute::wing(parts.body); return parts; }
    if (visual==V::Harness) { chute::pack(parts.body); return parts; }
    if (visual==V::Riser || visual==V::Line || visual==V::Toggle) {
        rod(parts.body,{0,0,0},{0,1,0},1.f,visual==V::Riser ? chute::dark :
                                            visual==V::Line ? chute::ivory : chute::red);
        return parts;
    }
    if (visual == weapons::Visual::MilitaryBag) {
        MeshBuilder m(parts.body);
        const Surface canvas{Material::Cloth, {.20f, .24f, .12f}};
        const Surface webbing{Material::Cloth, {.098f, .122f, .062f}};
        const Surface steel{Material::Aluminum, {.31f, .31f, .25f}};
        m.surface = canvas;
        m.box({0, 0, .015f}, {.143f, .165f, .07f});
        m.box({0, -.047f, .094f}, {.118f, .073f, .025f});
        m.box({0, .134f, .055f}, {.146f, .04f, .045f});
        for (float side : {-1.f, 1.f}) {
            const float x = side * .103f;
            m.surface = webbing;
            m.box({x, .028f, .118f}, {.014f, .118f, .006f});
            m.box({side * .15f, -.06f, .022f}, {.023f, .079f, .047f});
            rod(parts.body, {x,.088f,.04f}, {x,.22f,-.11f}, .018f, webbing);
            rod(parts.body, {x,.22f,-.11f}, {x,.175f,-.232f}, .018f, webbing);
            m.surface = steel;
            m.box({x, .052f, .127f}, {.019f, .015f, .006f});
        }
        return parts;
    }
    if (visual == weapons::Visual::Tracer) {
        tube(parts.body, {{0, 0, .025f, .025f}, {3.f, 0, .012f, .012f}},
             {Material::Lamp,{1.f,.63f,.19f}}, 6);
        return parts;
    }
    if (visual == weapons::Visual::Bomb) {
        const Surface iron{Material::TrimPaint,{.17f,.20f,.105f}};
        tube(parts.body,{{-1.08f,0,.045f,.045f},{-.94f,0,.19f,.19f},{-.63f,0,.265f,.265f},
                         {.28f,0,.265f,.265f},{.93f,0,.088f,.088f}},iron,14);
        tube(parts.body,{{-.6f,0,.269f,.269f},{-.49f,0,.269f,.269f}},
             {Material::TrimPaint,{.78f,.56f,.085f}},14);
        MeshBuilder m(parts.body);
        m.surface=iron;
        m.box({0,0,.79f},{.36f,.019f,.3f});
        m.box({0,0,.79f},{.019f,.36f,.3f});
        return parts;
    }
    if (visual == weapons::Visual::Missile || visual==weapons::Visual::Incendiary) {
        const Surface paint{Material::TrimPaint,{.61f,.63f,.59f}};
        tube(parts.body, {{-1.22f,0,.026f,.026f}, {-.92f,0,.105f,.105f}, {1.16f,0,.105f,.105f}}, paint, 10);
        MeshBuilder m(parts.body);
        m.surface = paint;
        if (visual==weapons::Visual::Incendiary) {
            m.surface={Material::TrimPaint,{.93f,.19f,.025f}};
            tube(parts.body,{{-.86f,0,.11f,.11f},{-.33f,0,.11f,.11f}},m.surface,10);
        }
        m.box({0,0,.94f},{.32f,.015f,.18f});
        m.box({0,0,.94f},{.015f,.32f,.18f});
        return parts;
    }
    if (id==Id::Flare) {
        const Surface orange{Material::TrimPaint,{1.f,.136f,.012f}};
        const Surface metal{Material::Aluminum,{.31f,.35f,.38f}};
        const Surface grip{Material::Rubber,{.095f,.075f,.072f}};
        tube(parts.body,{{-.196f,.034f,.038f,.038f},{-.08f,.034f,.04f,.04f},
                         {-.07f,.034f,.044f,.044f},{.021f,.034f,.044f,.044f}},orange,12);
        tube(parts.body,{{-.199f,.034f,.029f,.029f},{-.1965f,.034f,.037f,.037f}},grip,12);
        tube(parts.body,{{-.164f,.034f,.039f,.039f},{-.151f,.034f,.039f,.039f}},metal,12);
        MeshBuilder m(parts.body);
        m.surface=orange;
        m.box({0,-.013f,-.018f},{.026f,.018f,.051f});
        m.box({0,-.116f,.01f},{.027f,.009f,.034f});
        m.box({0,-.059f,-.059f},{.008f,.004f,.041f});
        m.box({0,-.041f,-.096f},{.008f,.019f,.004f});
        m.surface=grip;
        m.box({0,-.067f,.01f},{.026f,.044f,.031f});
        m.box({0,.028f,.033f},{.026f,.036f,.013f});
        m.surface=metal;
        m.box({0,.068f,.047f},{.01f,.018f,.015f});
        m.box({0,-.037f,-.041f},{.006f,.014f,.004f});
        m.box({0,-.012f,-.054f},{.031f,.009f,.009f});
        return parts;
    }
    if (id == Id::Hands) {
        const Surface skin{Material::Skin, {.66f, .42f, .30f}};
        const Surface cuff{Material::Plaid, {.31f, .024f, .022f}};
        const Surface sleeve{Material::Plaid, {.40f, .030f, .030f}};
        tube(parts.body, {{-.095f,.0f,.031f,.019f}, {-.079f,0,.043f,.027f},
                          {-.042f,0,.042f,.025f}, {0,0,.031f,.021f}, {.045f,0,.03f,.025f}}, skin);
        for (int i = 0; i < 4; ++i) {
            const float x = .021f * (float(i) - 1.5f);
            const float tip = -.109f + .0015f * float((i - 1) * (i - 1));
            tube(parts.body, {{tip,-.006f,.009f,.009f,x}, {tip+.01f,-.006f,.011f,.023f,x},
                              {-.072f,-.015f,.011f,.016f,x}, {-.063f,-.017f,.008f,.009f,x}}, skin, 10);
        }
        tube(parts.body, {{-.087f,-.027f,.009f,.008f,-.021f}, {-.068f,-.02f,.014f,.014f,-.035f},
                          {-.037f,-.009f,.012f,.018f,-.033f}, {-.018f,0,.01f,.012f,-.025f}}, skin);
        tube(parts.body, {{.009f,0,.036f,.029f}, {.014f,0,.038f,.032f}, {.054f,0,.038f,.033f}}, cuff);
        tube(parts.body, {{.048f,0,.039f,.034f}, {.067f,0,.046f,.041f}, {.09f,0,.042f,.037f},
                          {.115f,0,.048f,.041f}, {.31f,0,.06f,.057f}}, sleeve);
        return parts;
    }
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
    weaponFinish(mesh,id);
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

        mesh.surface = i == 0 ? Surface{Material::FloorBoards, {0.72f, 0.53f, 0.35f}} :
                                Surface{Material::TrimPaint, {0.19f, 0.24f, 0.20f}};
        mesh.box(part.centre, part.half);
    }
    // Keep the pickup plane and the original frame clear. Fit battens
    // and a row of recessed field drawers under the solid top.
    constexpr Surface steel{Material::TrimPaint,{.17f,.22f,.19f}};
    constexpr Surface lip{Material::TrimPaint,{.48f,.52f,.45f}};
    constexpr Surface wood{Material::FloorBoards,{.55f,.37f,.225f}};
    constexpr Surface shade{Material::TrimPaint,{.071f,.086f,.067f}};
    for (float side:{-1.f,1.f}) {
        mesh.surface=steel;
        mesh.box({0,.736f,side*.425f},{1.36f,.044f,.036f});
        mesh.box({side*1.42f,.175f,0},{.042f,.047f,.402f});
        mesh.box({side*1.42f,.73f,0},{.036f,.046f,.4f});
        for (float end:{-1.f,1.f}) {
            mesh.surface=shade;
            mesh.box({side*1.42f,.04f,end*.43f},{.064f,.04f,.064f});
            mesh.surface=lip;
            mesh.box({side*1.42f,.68f,end*.484f},{.038f,.032f,.009f});
        }
        mesh.surface=wood;
        mesh.box({0,.724f,side*.514f},{1.31f,.059f,.041f});
        for (int j=-1;j<=1;++j) {
            const float x=j*.862f;
            mesh.surface=steel;
            mesh.box({x,.717f,side*.562f},{.411f,.066f,.008f});
            mesh.surface=shade;
            mesh.box({x,.715f,side*.571f},{.116f,.032f,.004f});
            mesh.surface=lip;
            mesh.box({x,.728f,side*.578f},{.094f,.009f,.006f});
        }
    }
    return source;
}

}

#pragma once

#include "daylight.hpp"
#include "scene.hpp"

#include <cmath>

namespace gen::cinders {

// Shared with cinders.glsl. Rubber provides a matte, opaque base without
// scheduling glass, lamps or window lights on the remains. Only tagged
// surfaces use this treatment. The low bytes count 90 s ash intervals
// and 1 s ember intervals respectively.
enum class Kind : unsigned { Wood, Steel, Glass, Tyre };
constexpr unsigned kAshSeconds=90;
constexpr unsigned kMask=0xfffc0000u,kTag=0x53440000u;
constexpr unsigned tag(Kind kind,unsigned heat,unsigned tenthsOfDay) {
    const auto ash=unsigned(dayclock::kCycle*tenthsOfDay/(10*kAshSeconds));
    return kTag | unsigned(kind)<<16 | ash<<8 | heat;
}
static_assert(unsigned(Material::Rubber)==20 && dayclock::kCycle*4/kAshSeconds<256);

constexpr unsigned kTyreSeconds=165;
constexpr float kBlackSeconds=480.f;
inline float smoke(float age) {
    return .7f*(1.f-glm::smoothstep(25.f,float(kTyreSeconds),age));
}

// Keep paint visible for at least seven minutes. The driver, traffic and
// patrol paths supply the age of this particular shell, including replay.
inline glm::vec3 paint(glm::vec3 original,float age) {
    const auto t=age<0.f ? 1.f : glm::clamp(age/kBlackSeconds,0.f,1.f);
    return glm::mix(original,glm::vec3(.034f,.031f,.029f),t*(.45f+.55f*t));
}

// Run only when caching each model. All its wrecks share geometry,
// including the same car seen at two ages during replay.
inline void wreck(std::vector<Vertex>& part) {
    for (auto& v:part) {
        const auto m=Material(v.material);
        if (m==Material::CarPaint) {
            v.windowId=tag(Kind::Steel,94,26);
            continue;
        }
        v.material=unsigned(Material::Rubber);
        if (m==Material::Glass || m==Material::CarGlass) {
            v.windowId=tag(Kind::Glass,0,20);
            v.color=glm::vec3(.019f,.017f,.015f);
        } else if (m==Material::Rubber) {
            v.windowId=tag(Kind::Tyre,kTyreSeconds,33);
            v.color=glm::vec3(.038f,.032f,.028f);
        } else {
            v.windowId=tag(Kind::Steel,94,26);
            const float rust=.5f+.5f*std::sin(glm::dot(v.pos,glm::vec3(5.1f,3.7f,4.3f)));
            v.color=glm::mix(glm::vec3(.056f,.052f,.05f),glm::vec3(.235f,.095f,.042f),rust*rust);
        }
    }
}

}

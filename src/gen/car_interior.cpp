#include "gen/car_shape.hpp"
#include "gen/steering_loop.hpp"
#include "gen/airport_carts.hpp"
#include "gen/formula.hpp"
#include "gen/motorcycle.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gen::car_detail {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
const Surface kDash{Material::TrimPaint, {0.075f, 0.075f, 0.08f}};                 
const Surface kCarpet{Material::Cloth, {0.07f, 0.07f, 0.075f}};
const Surface kDial{Material::Lamp, {0.35f, 0.22f, 0.06f}};                            
const Surface kScreen{Material::Glass, {0.2f, 0.22f, 0.25f}};
const Surface kChrome{Material::Aluminum, {0.8f, 0.8f, 0.8f}};

                                                                             
Surface seatCloth(Model m) {
    switch (m) {
        case Model::Executive: return {Material::Cloth,{.38f,.19f,.09f}};
        case Model::Hatchback: return {Material::Cloth,{.13f,.19f,.26f}};
        case Model::Pickup: return {Material::Cloth,{.22f,.2f,.16f}};
        case Model::Sedan: return {Material::Cloth, {0.42f, 0.36f, 0.29f}};
        case Model::Roadster: return {Material::Cloth,{.46f,.174f,.067f}};
        case Model::Saetta: return {Material::Cloth,{.089f,.036f,.027f}};
        case Model::Coupe: return {Material::Cloth, {0.06f, 0.06f, 0.065f}};
        case Model::Suv: return {Material::Cloth, {0.26f, 0.26f, 0.28f}};
        default: return {Material::Cloth, {0.18f, 0.18f, 0.19f}};
    }
}

                                                                               
float underOver(const Shape& s, float z0, float z1) {
    float y = s.sill;
    for (float z = z0; z <= z1 + 1e-4f; z += 0.05f) y = std::max(y, sectionAt(s, z).under);
    return y;
}

                                                              
float headroom(const Shape& s, float z) { return sectionAt(s, z).roof - 0.08f; }

                                                                                               
void back(MeshBuilder& m, glm::vec3 foot, glm::vec3 top, float halfWidth, float thick) {
    const glm::vec3 along = glm::normalize(top - foot);
    const glm::vec3 behind = glm::normalize(glm::cross(glm::vec3(1.0f, 0.0f, 0.0f), along)) * thick;
    const glm::vec3 side(halfWidth, 0.0f, 0.0f);
    m.beam(foot - side, top - side, side * 2.0f, behind);
}

                                                
void seat(MeshBuilder& m, const Shape& s, float x, float halfWidth, float top, float front, float rear,
          float floor, Surface cloth, bool headrest, float tilt = .25f, bool hideRest = false) {
    m.surface = kDash;
    const float thickness = std::min(.13f, top - floor), base = top - thickness;
    if (base > floor + 0.02f)
        m.box({x, (base + floor) * 0.5f, (front + rear) * 0.5f}, {halfWidth * 0.75f, (base - floor) * 0.5f, (front - rear) * 0.4f});
    m.surface = cloth;
    m.box({x, (top + base) * .5f, (front + rear) * 0.5f}, {halfWidth, thickness * .5f, (front - rear) * 0.5f});
    const float zTop = rear - 0.6f * tilt;
    const float height = std::clamp(headroom(s, zTop) - (headrest ? 0.2f : 0.05f) - top, 0.15f, 0.58f);
    const glm::vec3 foot(x, top - 0.1f, rear + 0.02f), up(x, top + height, rear + 0.02f - height * tilt);
    back(m, foot, up, halfWidth - .012f, 0.12f);
    if (headrest && !hideRest) m.box({x, up.y + 0.1f, up.z - 0.07f}, {0.13f, 0.09f, 0.05f});
}

}              

Cabin cabinOf(const Shape& s) {
    Cabin c{};
    c.floor = s.sill + 0.03f;
    c.dash = s.wsBase - 0.5f;
    c.frontBack = c.dash - 0.85f;
    c.seatX = std::min(0.38f, s.width * 0.21f);
    // Reserve room for a full-size torso before choosing the seat riser.
    // In low cars rake the backrest and bring the steering column closer.
    const float target = s.rearGlass ? s.roof - 1.055f : std::min(s.belt - .5f, s.roof - 1.095f);
    c.seatTop = std::max({target, c.floor + .12f, underOver(s, c.frontBack, c.frontBack + .5f) + .13f});
    c.recline = .23f + 2.2f * std::clamp(c.seatTop + 1.055f - s.roof, 0.f, .13f);
    const float rearArch = -s.wheelbase * 0.5f + s.wheelR + 0.1f;                          
    c.rear = s.rearGlass && !s.midEngine;
    c.rearFront = c.frontBack - 0.22f;
    c.rearBack = std::min(rearArch, c.rearFront - 0.15f);
    c.liningFrom = s.rearGlass ? s.blBase : c.frontBack - 0.3f;
    c.wheel = {c.seatX, std::min({s.belt+.02f,s.roof-.46f,c.seatTop+.525f}), c.dash-.12f-.24f*c.recline};
    return c;
}

void addSteeringWheel(MeshBuilder& m, bool detailed) {
    constexpr float r = kSteeringRim;
    m.surface = kDash;
    const auto at = [&](float a) { return glm::vec3(std::cos(a), std::sin(a), 0.0f); };
    steeringLoop(m,r,.014f,detailed ? 28 : 14);
    for (const float a : {-0.5f * kPi, 0.0f, kPi}) {                 
        const glm::vec3 d = at(a), side = glm::vec3(-d.y, d.x, 0.0f) * 0.03f, deep(0.0f, 0.0f, 0.02f);
        m.beam(d * 0.04f - side * 0.5f, d * (r - 0.01f) - side * 0.5f, side, deep);
    }
    m.box({0.0f, 0.0f, 0.02f}, {0.055f, 0.055f, 0.03f});            
    m.box({0.0f, 0.0f, 0.2f}, {0.03f, 0.03f, 0.15f});                  
}

void addInterior(MeshBuilder& m, const Shape& s, Model model, bool wheel, bool detailed) {
    const Cabin c = cabinOf(s);
    const Surface cloth = seatCloth(model);
    const float hw = s.width * 0.5f, inner = hw - 0.1f;
    const float frontArch = s.wheelbase * 0.5f - s.wheelR - 0.1f;

                                                       
    m.surface = kCarpet;
    float lastFloor = 0.f;
    const float floorTo = std::min(s.wsBase, frontArch + 0.6f);
    for (float z = c.liningFrom; z < floorTo - 1e-3f; z += 0.25f) {
        const float z1 = std::min(z + 0.25f, floorTo);
        const float y = std::max(c.floor, underOver(s, z, z1) + 0.03f);
        m.box({0.0f, y - 0.02f, (z + z1) * 0.5f}, {inner, 0.02f, (z1 - z) * 0.5f}, kTop);
        // The floor steps over the wheel wells. Cover the full riser, including
        // steep steps where a fixed thickness left sky between the panels.
        if (lastFloor && std::abs(y-lastFloor)>.0001f)
            m.box({0,(y+lastFloor)*.5f,z+(y>lastFloor?.003f:-.003f)},
                  {inner,std::abs(y-lastFloor)*.5f,.003f},y>lastFloor?kBack:kFront);
        lastFloor=y;
    }

                                                                  
    for (const float x : {c.seatX, -c.seatX})
        seat(m, s, x, 0.24f, c.seatTop, c.frontBack + 0.5f, c.frontBack, c.floor, cloth, true, c.recline,
             detailed && s.midEngine && x > 0.f);
    if (c.rear) {
        const float top = std::max(c.seatTop - 0.04f, underOver(s, c.rearBack, c.rearFront) + 0.16f);
        const float benchW = hw - kInset - s.tumble - 0.1f;
        seat(m, s, 0.0f, benchW, top, c.rearFront, c.rearBack, c.floor, cloth, false);
                                                            
        m.surface = kDash;
        const float shelfY = std::min(s.belt, s.tail) - 0.05f, from = c.rearBack - 0.2f;
        if (from > s.blBase + 0.05f)
            m.box({0.0f, shelfY, (from + s.blBase) * 0.5f}, {hw - 0.16f, 0.015f, (from - s.blBase) * 0.5f});
    } else {
        m.surface = kDash;
        const float z = c.frontBack - 0.25f, top = headroom(s, z) - 0.04f;
        const float split = s.belt - .023f;
        m.box({0.0f, (c.floor + split) * 0.5f, z}, {inner, (split - c.floor) * 0.5f, 0.02f});
        if (s.midEngine) {
            // The engine cover sits below the backlight. A full-height
            // van partition here blocked the view through the rear glass.
            const float length = z - .02f - s.blBase;
            m.box({0,split-.018f,s.blBase+.5f*length},{inner,.018f,.5f*length},kTop);
        } else if (!s.openTop)
            m.box({0.0f, (split + top) * 0.5f, z}, {hw - kInset - s.tumble - 0.16f, (top - split) * 0.5f, 0.02f});
    }

                                                                                               
    m.surface = kDash;
    const float dashLow = s.belt - 0.32f;
    const float dashTop = s.belt - 0.025f;
    const float dashFront = s.wsBase;
    // The footwell and the ends of the dash tuck inside the door lining.
    const float z=c.dash+.08f;
    const float wall = sectionAt(s,z).halfWidth-.048f;
    const float base = std::max(c.floor,underOver(s,z-.02f,z+.02f)+.008f);
    // Terminate the firewall under the dash pad, clear of its top surface.
    const float bulkTop = dashTop - .075f;
    m.box({0,(base+bulkTop)*.5f,z},{wall,(bulkTop-base)*.5f,.02f});
    for (float side : {-1.f,1.f}) {
        m.box({side*(wall-.078f),dashTop-.124f,c.dash+.105f},{.072f,.106f,.100f});
        m.box({side*(wall-.073f),dashTop-.021f,c.dash+.253f},{.079f,.027f,.243f});
    }
    const float dashWidth = std::min({sectionAt(s, c.dash).halfWidth,
                                      sectionAt(s, (c.dash + dashFront) * 0.5f).halfWidth,
                                      sectionAt(s, dashFront).halfWidth}) - kInset - 0.02f;
    m.box({0.0f, (dashLow + dashTop) * 0.5f, (c.dash + dashFront) * 0.5f},
          {dashWidth, (dashTop - dashLow) * 0.5f, (dashFront - c.dash) * 0.5f});
    m.box({c.seatX, s.belt + 0.04f, c.dash + 0.13f}, {0.17f, 0.04f, 0.12f});
    m.box({0.0f, dashLow - 0.12f, c.dash + 0.08f}, {0.13f, 0.12f, 0.1f});
    const float consoleTop = std::min(c.seatTop - 0.06f, dashLow - 0.06f);
    if (consoleTop > c.floor + 0.05f)
        m.box({0.0f, (c.floor + consoleTop) * 0.5f, (c.dash + c.frontBack) * 0.5f + 0.05f},
              {0.11f, (consoleTop - c.floor) * 0.5f, (c.dash - c.frontBack) * 0.5f - 0.05f});
    m.surface = kChrome;                   
    m.box({0.0f, consoleTop + 0.07f, c.dash - 0.25f}, {0.012f, 0.07f, 0.012f});
    m.surface = kDash;
    m.box({0.0f, consoleTop + 0.15f, c.dash - 0.25f}, {0.025f, 0.025f, 0.025f});
    m.surface = kDial;
    for (const float dx : {-0.07f, 0.07f}) m.box({c.seatX + dx, s.belt - 0.04f, c.dash + 0.001f}, {0.05f, 0.035f, 0.006f});
    m.surface = s.openTop ? Surface{Material::TrimPaint,{.37f,.126f,.042f}} : kScreen;
    m.box({0.0f, s.belt - 0.1f, c.dash - 0.005f}, {0.1f, 0.06f, 0.006f});

                                             
    const float mz = s.roofFront + 0.08f;
    const float my = s.openTop ? s.belt+.087f : headroom(s, mz)-.02f;
    m.surface = kDash;
    m.box({0.0f, my + (s.openTop ? -.06f : .03f), mz + .01f}, {.01f, s.openTop ? .06f : .03f, 0.01f});
    m.box({0.0f, my, mz}, {0.085f, 0.028f, 0.012f});
    m.surface = kChrome;                                 
    m.box({0.0f, my, mz - 0.013f}, {0.078f, 0.022f, 0.002f});

    if (detailed) {
        for (const float x : {c.seatX - .073f, c.seatX + .073f}) {
            const glm::vec3 centre(x, s.belt - .027f, c.dash - .009f);
            for (int tick = 0; tick < 9; ++tick) {
                const float a = -.63f + float(tick) * .55f;
                const glm::vec3 radial(std::cos(a), std::sin(a), 0);
                m.surface = kChrome;
                m.beam(centre + radial * .036f, centre + radial * .044f, {.001f, .001f, 0}, {0, 0, .002f});
            }
            m.surface = {Material::Lamp, {.77f, .14f, .04f}};
            m.beam(centre, centre + glm::vec3(-.023f, .028f, 0), {.002f, .001f, 0}, {0, 0, .002f});
        }
        m.surface = kDash;
        for (int vent = 0; vent < 5; ++vent)
            m.box({-c.seatX, s.belt - .081f + .012f * float(vent), c.dash - .008f}, {.105f, .003f, .007f});
        m.surface = kChrome;
        for (int button = 0; button < 5; ++button)
            m.box({-.068f + .034f * float(button), s.belt - .181f, c.dash - .011f}, {.010f, .007f, .009f});
        m.surface = kCarpet;
        for (int pedal = 0; pedal < 2; ++pedal)
            m.box({c.seatX - .06f + .11f * float(pedal), c.floor + .10f, c.dash + .11f}, {.033f, .060f, .011f});
    }

    if (!wheel) return;
    std::vector<Vertex> rim;
    MeshBuilder w(rim);
    addSteeringWheel(w);
    const glm::mat4 frame = glm::rotate(glm::translate(glm::mat4(1.0f), c.wheel), kWheelTilt, glm::vec3(1.0f, 0.0f, 0.0f));
    for (Vertex v : rim) {
        v.pos = glm::vec3(frame * glm::vec4(v.pos, 1.0f));
        v.normal = glm::normalize(glm::vec3(frame * glm::vec4(v.normal, 0.0f)));
        m.vertices().push_back(v);
    }
}

}

namespace gen {
using namespace car_detail;

glm::vec3 carEye(Model model) {
    if (isFormula(model)) return formula::eye;
    if (isCart(model)) return cart::cabin(model).seat+glm::vec3(0,.84f,.035f);
    if (isBike(model)) return bike::eye(model);
    const Shape s = shapeOf(model);
    const Cabin c = cabinOf(s);
    const float z = c.frontBack + .19f - .35f * (c.recline - .23f);
    const float ceiling = sectionAt(s, z).roof - .18f;
    const float sight = std::max({c.seatTop + .8f, c.wheel.y + kSteeringRim + .09f, s.belt + .215f});
    return {c.seatX - .055f, std::min(sight, ceiling), z};
}
CarCabin carCabin(Model model) {
    if (isFormula(model)) return formula::cockpit;
    if (isCart(model)) return cart::cabin(model);
    if (isBike(model)) return {bike::saddle(model), {.43f,0,.3f}, -.4f, 1.1f};
    const Shape s = shapeOf(model);
    const Cabin c = cabinOf(s);
    const DoorSpan d = doorSpan(s);
    const bool van = model == Model::Van || model == Model::BoxVan;
    const float z = c.frontBack + (van ? .26f : .245f);
    // The head is above and behind the hip, clear of the sloping windscreen.
    const float behind = van ? .16f : .39f;
    const float roof = std::min(sectionAt(s, z - behind).roof, sectionAt(s, z + .08f).roof);
    return {{c.seatX, c.seatTop, z}, {sectionAt(s, d.to).halfWidth, 0.f, d.to}, d.from, roof - c.seatTop - .065f, c.floor};
}
glm::mat4 carSteeringFrame(Model model, float steer) {
    if (isFormula(model)) return formula::steering(steer);
    if (isCart(model)) return cart::steering(model,steer);
    const glm::mat4 f = glm::rotate(glm::translate(glm::mat4(1.0f), cabinOf(shapeOf(model)).wheel), kWheelTilt, glm::vec3(1, 0, 0));
    return glm::rotate(f, steer * kWheelLock, glm::vec3(0, 0, 1));
}
glm::mat4 carDoorFrame(Model model, int side, float open) {
    glm::vec3 h = carCabin(model).hinge;
    if (side != 0) h.x = -h.x;
    const float a = (side == 0 ? -1.0f : 1.0f) * kDoorOpen * std::clamp(open, 0.0f, 1.0f);
    return glm::translate(glm::mat4(1.0f), h) * glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 1, 0)) *
           glm::translate(glm::mat4(1.0f), -h);
}

}

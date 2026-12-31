#include "gen/aircraft.hpp"

#include "gen/bomber.hpp"
#include "gen/widebody.hpp"
#include "mesh.hpp"

#include <array>
#include <cmath>
#include <numbers>

namespace gen {

namespace {

const Surface kWhite{Material::TrimPaint, {0.93f, 0.93f, 0.9f}};
const Surface kRed{Material::TrimPaint, {0.7f, 0.1f, 0.08f}};
const Surface kNavy{Material::TrimPaint, {0.1f, 0.17f, 0.38f}};
const Surface kGrey{Material::TrimPaint, {0.46f, 0.49f, 0.52f}};
const Surface kCanopyGlass{Material::CarGlass, {0.52f, 0.64f, 0.72f}};
const Surface kDark{Material::Rubber, {0.12f, 0.12f, 0.12f}};
const Surface kMetal{Material::Aluminum, {0.6f, 0.6f, 0.62f}};

}              

CraftSpec craftSpec(Craft c) {
    CraftSpec s;
    switch (c) {
        case Craft::Bomber: return bomber::spec();
        case Craft::Widebody:
            s.mass = 265000.f, s.vMax = 265.f, s.vTakeoff = 76.f, s.accel = 3.25f;
            s.rollRate = .68f, s.pitchRate = .4f, s.yawRate = .3f;
            s.nose = {0,0,23.2f}, s.mainL = {5.4f,0,-3.15f};
            s.strut = 1.15f, s.wheelR = .665f, s.bogies = true;
            s.hullCentre = {0,5.63f,3.8f}, s.hullHalf = {3.17f,3.03f,27.7f};
            s.wingCentre = {0,4.48f,-1.7f}, s.wingHalf = {31.f,.48f,5.1f};
            s.door = {4.65f,0,kWidebodyDoors[0]}, s.eye = {.65f,7.04f,27.65f};
            s.probes = {{0,4.4f,32.4f}, {0,5.8f,-32.4f}, {31,6.6f,-9}, {-31,6.6f,-9},
                        {0,2.52f,-18.f}, {0,2.52f,20.f}, {10.5f,.95f,7}, {-10.5f,.95f,7},
                        {19.5f,1.42f,2}, {-19.5f,1.42f,2}};
            return s;
        case Craft::Ultralight:
            s.mass = 335.f, s.vMax = 51.f, s.vTakeoff = 17.f, s.accel = 5.5f;
            s.rollRate = 1.8f, s.pitchRate = .88f, s.yawRate = .6f;
            s.nose = {0,0,1.63f}, s.mainL = {.91f,0,-.22f}, s.strut = .44f, s.wheelR = .26f;
            s.hullCentre = {0,1.4f,-.41f}, s.hullHalf = {.41f,.57f,2.52f};
            s.wingCentre = {0,2.08f,0}, s.wingHalf = {3.8f,.08f,.65f};
            s.prop = {0,1.19f,2.16f};
            s.door = {1.38f,0,.24f}, s.eye = {0,1.74f,0};
            s.probes = {{0,.24f,2.16f}, {0,1.28f,-3.04f}, {3.8f,2.08f,0}, {-3.8f,2.08f,0},
                        {0,.82f,1.12f}, {0,1,-1.7f}};
            return s;
        case Craft::Jet:
            s.mass = 7000.0f, s.vMax = 250.0f, s.vTakeoff = 69.0f, s.accel = 8.0f;
            s.rollRate = 1.6f, s.pitchRate = 0.7f, s.yawRate = 0.4f;
            s.nose = {0.0f, 0.0f, 5.0f}, s.mainL = {1.35f, 0.0f, -0.8f}, s.strut = 0.6f, s.wheelR = 0.35f;
            s.hullCentre = {0.0f, 1.75f, 0.0f}, s.hullHalf = {0.85f, 0.9f, 7.4f};
            s.wingCentre = {0.0f, 1.05f, -1.2f}, s.wingHalf = {6.7f, 0.15f, 1.6f};
            s.door = {2.2f, 0.0f, 3.8f}, s.eye = {0.32f, 2.36f, 4.7f};
            s.probes = {{0, 1.4f, 7.6f}, {0, 1.6f, -7.4f}, {6.7f, 1.25f, -2.3f}, {-6.7f, 1.25f, -2.3f}, {0, 0.83f, 0}, {0, 0.9f, -3.0f}};
            return s;
        case Craft::Fighter:
            s.mass = 12000.0f, s.vMax = 850.0f, s.vTakeoff = 75.0f, s.accel = 22.0f;
            s.rollRate = 4.0f, s.pitchRate = 1.4f, s.yawRate = 0.6f;
            s.nose = {0.0f, 0.0f, 4.5f}, s.mainL = {1.25f, 0.0f, -1.0f}, s.strut = 0.8f, s.wheelR = 0.38f;
            s.hullCentre = {0.0f, 1.95f, 0.0f}, s.hullHalf = {0.9f, 0.8f, 7.4f};
            s.wingCentre = {0.0f, 1.85f, -1.5f}, s.wingHalf = {4.75f, 0.12f, 3.0f};
            s.door = {2.0f, 0.0f, 3.5f}, s.eye = {0.0f, 2.75f, 3.4f};
            s.probes = {{0, 1.9f, 7.6f}, {0, 1.4f, -7.4f}, {4.75f, 1.8f, -3.3f}, {-4.75f, 1.8f, -3.3f}, {0, 1.0f, 1.5f}, {2.8f, 1.85f, -6.8f}, {-2.8f, 1.85f, -6.8f}};
            return s;
        case Craft::PoliceHeli:
        case Craft::AttackHeli:
        case Craft::Heli:                                                            
            s.mass = 2200.0f, s.vMax = 67.0f, s.vTakeoff = 20.0f, s.accel = 0.0f;
            s.rollRate = 1.5f, s.pitchRate = 1.2f, s.yawRate = 1.3f;
            s.nose = {0.0f, 0.0f, 1.5f}, s.mainL = {1.0f, 0.0f, -0.9f}, s.strut = 0.25f, s.wheelR = 0.05f;
            s.hullCentre = {0.0f, 1.4f, 0.2f}, s.hullHalf = {0.8f, 0.85f, 2.3f};
            s.wingCentre = {0.0f, 1.65f, -4.6f}, s.wingHalf = {0.25f, 0.3f, 2.3f};
            s.prop = {0.0f, 2.7f, 0.2f};
            s.door = {1.9f, 0.0f, 0.8f}, s.eye = {0.30f, 1.75f, 0.82f};
            s.probes = {{0, 1.0f, 2.6f}, {0, 1.75f, -7.0f}, {0.85f, 1.4f, 0.2f}, {-0.85f, 1.4f, 0.2f}, {0, 0.5f, 0.2f}};
            return s;
        default:           
            s.nose = {0.0f, 0.0f, 2.5f}, s.mainL = {1.2f, 0.0f, -0.25f}, s.strut = 0.5f, s.wheelR = 0.28f;
            s.hullCentre = {0.0f, 1.45f, -0.5f}, s.hullHalf = {0.55f, 0.6f, 4.0f};
            s.wingCentre = {0.0f, 2.2f, 0.05f}, s.wingHalf = {5.5f, 0.08f, 0.8f};
            s.prop = {0.0f, 1.25f, 3.5f};
            s.door = {1.7f, 0.0f, 0.6f}, s.eye = {0.25f, 1.83f, 0.0f};
            s.probes = {{0, 0.3f, 3.5f}, {0, 1.2f, -4.6f}, {5.5f, 2.2f, 0}, {-5.5f, 2.2f, 0}, {0, 0.8f, 1.6f}, {0, 0.95f, -2.0f}};
            return s;
    }
}

std::vector<Vertex> craftBody(Craft c, bool detailed) {
    Out out;
    const auto spec = craftSpec(c);
    if (c == Craft::Bomber) return bomber::body(spec,detailed);
    if (c == Craft::Widebody) return widebody::body(spec.eye,detailed);
    const auto eye = spec.eye;
    const float panelZ = eye.z + 0.62f;
    const bool twinSeat = c==Craft::Jet || c==Craft::Cessna;
    const float panelWidth = c==Craft::Jet ? .52f : spec.hullHalf.x * (twinSeat ? .86f : .63f);
    const glm::vec3 brow(panelWidth,eye.y-.165f,panelZ+.09f);
    switch (c) {
        case Craft::Ultralight: {
            const Surface yellow{Material::TrimPaint,{1.f,.64f,.035f}};
            const Canopy canopy{-.51f,1.24f,kCanopyGlass,detailed,brow};
            tube(out, {{-3.04f,1.5f,.07f,.09f}, {-1.64f,1.46f,.15f,.18f}, {-.51f,1.42f,.38f,.56f},
                       {.42f,1.42f,.43f,.61f}, {1.24f,1.26f,.39f,.29f}, {1.83f,1.21f,.37f,.32f},
                       {2.f,1.19f,.29f,.26f}}, yellow, 20, &canopy);
            panel(out, {{0,2.08f},{3.47f,2.11f},{.65f,-.65f},{.58f,-.58f},.16f,.12f}, yellow);
            panel(out, {{3.47f,2.11f},{3.8f,2.14f},{.58f,-.58f},{.52f,-.52f},.12f,.09f}, kNavy);
            for (float side : {-1.f,1.f}) {
                for (float z : {-.39f,.37f})
                    rod(out, {side*.32f,1.12f,0}, {side*2.15f,2.06f,z}, .025f, kNavy);
                rod(out, {side*.34f,1.14f,-.48f}, {side*.31f,2.06f,-.48f}, .026f, kNavy);
                rod(out, {side*.34f,1.22f,1.12f}, {side*.29f,2.06f,.42f}, .023f, kNavy);
            }
            panel(out, {{0,1.47f},{1.17f,1.47f},{-2.27f,-3.02f},{-2.48f,-2.97f},.08f,.055f}, yellow);
            panel(out, {{0,1.56f},{0,2.39f},{-2.06f,-3.07f},{-2.62f,-3.11f},.09f,.06f,true}, kNavy, false);
            break;
        }
        case Craft::Jet: {
            const Canopy canopy{4.36f, 6.40f, kCanopyGlass, detailed, brow};
            Out shell;
            tube(shell, {{-7.4f, 2.0f, 0.12f, 0.15f}, {-4.8f, 1.85f, 0.6f, 0.65f}, {-2.5f, 1.75f, 0.85f, 0.92f},
                       {4.36f, 1.75f, 0.85f, 0.88f}, {4.48f, 1.75f, 0.84f, 0.9f}, {5.14f, 1.75f, 0.81f, 0.9f},
                       {6.4f, 1.67f, 0.63f, 0.46f}, {7.1f, 1.6f, 0.45f, 0.49f},
                       {7.6f, 1.55f, 0.08f, 0.08f}}, kWhite, 24, &canopy);
            for (std::size_t i=0;i<shell.size();i+=3) {
                const auto* t=shell.data()+i;
                if (t->material==std::uint32_t(Material::CarGlass))
                    widebody::glazing::windows(out,t,detailed,kWhite,widebody::window,widebody::glazing::business);
                else out.insert(out.end(),t,t+3);
            }
            for (int i=0;i<7;++i) {
                const float z=4.f-.95f*i;
                const float height=glm::mix(.92f,.88f,(z+2.5f)/6.86f);
                const auto wall=[&](float y) { return widebody::section((y-1.75f)/height,.85f,24); };
                for (float side:{-1.f,1.f}) widebody::cabinWindow(out,side,1.98f,z,.74f,wall);
            }
            panel(out, {{0.0f, 0.95f}, {6.7f, 1.25f}, {1.6f, -2.4f}, {-1.3f, -2.5f}, 0.3f, 0.12f}, kWhite);
            for (const float x : {1.45f, -1.45f}) {
                tube(out, {{-6.2f, 2.15f, 0.33f, 0.33f, x}, {-5.6f, 2.15f, 0.45f, 0.45f, x}, {-3.6f, 2.15f, 0.48f, 0.48f, x}, {-3.4f, 2.15f, 0.3f, 0.3f, x}}, kMetal, 12);
                hexa(out, {glm::vec3(x * 0.45f, 2.0f, -4.0f), {x * 0.45f, 2.0f, -5.3f}, {x * 0.8f, 2.0f, -5.3f}, {x * 0.8f, 2.0f, -4.0f},
                           {x * 0.45f, 2.3f, -4.0f}, {x * 0.45f, 2.3f, -5.3f}, {x * 0.8f, 2.3f, -5.3f}, {x * 0.8f, 2.3f, -4.0f}}, kWhite);
            }
            panel(out, {{0.0f, 2.4f}, {0.0f, 4.4f}, {-4.9f, -7.3f}, {-6.6f, -7.7f}, 0.2f, 0.14f, true}, kNavy, false);
            panel(out, {{0.0f, 4.35f}, {2.6f, 4.35f}, {-6.5f, -7.7f}, {-7.2f, -7.9f}, 0.12f, 0.08f}, kNavy);
            break;
        }
        case Craft::Fighter: {
            for (float x : {-2.85f, 2.85f}) {
                rod(out, {x,1.28f,-.56f}, {x,1.8f,-.56f}, .084f, kGrey);
                tube(out, {{-1.85f,1.28f,.11f,.11f,x}, {.33f,1.28f,.11f,.11f,x},
                           {.62f,1.28f,.028f,.028f,x}}, kWhite);
            }
            tube(out, {{4.25f,1.67f,.06f,.06f,.39f}, {6.27f,1.67f,.06f,.06f,.39f}}, kDark);
            const Canopy canopy{2.63f, 5.25f, kCanopyGlass, detailed, brow};
            tube(out, {{-7.4f, 1.95f, 0.55f, 0.55f}, {-6.5f, 1.95f, 0.65f, 0.62f}, {-4.5f, 1.95f, 0.85f, 0.75f},
                       {2.63f, 1.95f, 0.81f, 0.75f}, {3.04f, 1.95f, 0.65f, 1.04f}, {4.0f, 1.95f, 0.61f, 1.02f},
                       {5.25f, 1.99f, 0.48f, 0.54f}, {6.5f, 1.95f, 0.35f, 0.35f},
                       {7.6f, 1.95f, 0.06f, 0.06f}}, kGrey, 16, &canopy);
            tube(out, {{-7.9f, 1.95f, 0.5f, 0.5f}, {-7.3f, 1.95f, 0.56f, 0.56f}}, kMetal, 14);
            hexa(out, {glm::vec3(0.5f, 1.0f, 3.2f), {0.5f, 1.0f, 0.5f}, {-0.5f, 1.0f, 0.5f}, {-0.5f, 1.0f, 3.2f},
                       {0.5f, 1.45f, 3.2f}, {0.5f, 1.45f, 0.5f}, {-0.5f, 1.45f, 0.5f}, {-0.5f, 1.45f, 3.2f}}, kDark);
            panel(out, {{0.0f, 1.85f}, {4.75f, 1.8f}, {2.6f, -4.6f}, {-2.6f, -3.9f}, 0.25f, 0.08f}, kGrey);
            panel(out, {{0.0f, 2.6f}, {0.0f, 4.8f}, {-2.8f, -6.6f}, {-5.4f, -7.0f}, 0.2f, 0.12f, true}, kGrey, false);
            panel(out, {{0.0f, 1.85f}, {2.8f, 1.85f}, {-5.0f, -7.3f}, {-6.2f, -7.4f}, 0.1f, 0.06f}, kGrey);
            break;
        }
        case Craft::PoliceHeli:
        case Craft::AttackHeli:
        case Craft::Heli: {
            const bool armedHeli = c == Craft::AttackHeli;
            const bool police = c == Craft::PoliceHeli;
            const Surface fuselage = police ? kNavy : armedHeli ? Surface{Material::TrimPaint, {.16f,.19f,.11f}} : kWhite;
            const Surface trim = police ? kWhite : armedHeli ? kDark : Surface{Material::TrimPaint, {.12f,.3f,.62f}};
            const Canopy canopy{-0.57f, 2.5f, kCanopyGlass, detailed, brow};
            tube(out, {{-2.3f, 1.55f, 0.3f, 0.35f}, {-1.6f, 1.45f, 0.7f, 0.75f}, {-0.57f, 1.4f, 0.82f, 0.85f},
                       {0.45f, 1.36f, 0.82f, 0.85f}, {1.0f, 1.3f, 0.8f, 0.83f}, {2.5f, 1.05f, 0.4f, 0.42f},
                       {2.75f, 1.0f, 0.08f, 0.1f}}, fuselage, 16, &canopy);
            tube(out, {{-1.6f, 1.05f, 0.72f, 0.12f}, {1.3f, 1.05f, 0.72f, 0.12f}}, trim, 12);
            tube(out, {{-7.0f, 1.75f, 0.1f, 0.12f}, {-4.0f, 1.65f, 0.18f, 0.2f}, {-2.2f, 1.6f, 0.3f, 0.3f}}, trim, 12);
            hexa(out, {glm::vec3(0.5f, 2.0f, 0.9f), {0.5f, 2.0f, -1.4f}, {-0.5f, 2.0f, -1.4f}, {-0.5f, 2.0f, 0.9f},
                       {0.4f, 2.45f, 0.6f}, {0.4f, 2.45f, -1.2f}, {-0.4f, 2.45f, -1.2f}, {-0.4f, 2.45f, 0.6f}}, fuselage);
            rod(out, {0.0f, 2.4f, 0.2f}, {0.0f, 2.62f, 0.2f}, 0.08f, kMetal);             
            panel(out, {{0.0f, 1.7f}, {0.0f, 2.7f}, {-6.3f, -7.1f}, {-6.8f, -7.25f}, 0.1f, 0.06f, true}, trim, false);
            panel(out, {{0.0f, 1.7f}, {1.0f, 1.7f}, {-5.6f, -6.2f}, {-5.7f, -6.1f}, 0.06f, 0.05f}, trim);
            for (const float a : {0.0f, 1.5708f}) {                                            
                const glm::vec3 c(-0.14f, 2.3f, -6.9f), d(0.0f, 0.65f * std::cos(a), 0.65f * std::sin(a));
                rod(out, c - d, c + d, 0.035f, kDark);
            }
            if (police) {
                MeshBuilder detail(out);
                // The observer's searchlight and blue strobes sit outside the cockpit glazing.
                detail.surface=kDark;
                detail.box({0,.61f,1.8f},{.16f,.16f,.14f});
                detail.surface={Material::Lamp,{1.f,.96f,.86f}};
                detail.box({0,.61f,1.95f},{.115f,.115f,.025f});
                for (float side : {-1.f,1.f}) {
                    detail.surface={Material::Lamp,{.06f,.34f,1.4f}};
                    detail.box({side*.48f,2.24f,-.41f},{.085f,.073f,.23f});
                    detail.surface=kWhite;
                    detail.box({side*.814f,1.39f,-.72f},{.017f,.18f,.18f});
                    detail.surface={Material::TrimPaint,{1.f,.68f,.12f}};
                    detail.box({side*.837f,1.39f,-.72f},{.011f,.127f,.111f});
                }
            }
            if (armedHeli) {
                panel(out, {{.56f,1.36f}, {1.98f,1.31f}, {.58f,-.78f}, {.4f,-.5f}, .085f,.046f}, fuselage);
                for (float x : {-1.58f,1.58f}) {
                    tube(out, {{-.95f,1.05f,.22f,.22f,x}, {.98f,1.05f,.22f,.22f,x}}, trim, 12);
                    for (float shift : {-.092f,.092f})
                        for (float lift : {-.09f,.09f})
                            tube(out, {{.95f,1.05f+lift,.07f,.07f,x+shift},
                                       {1.1f,1.05f+lift,.07f,.07f,x+shift}}, kMetal, 8);
                }
                tube(out, {{1.55f,.71f,.22f,.195f}, {2.35f,.71f,.21f,.18f}}, trim);
                tube(out, {{2.25f,.66f,.06f,.06f}, {3.38f,.66f,.06f,.06f}}, kMetal);
            }
            break;
        }
        default: {
            const Canopy canopy{-0.55f, 1.68f, kCanopyGlass, detailed, brow};
            tube(out, {{-4.6f,1.65f,.08f,.1f}, {-2.5f,1.48f,.3f,.36f}, {-.55f,1.45f,.52f,.61f},
                       {.65f,1.45f,.60f,.69f}, {1.68f,1.32f,.58f,.33f,0,.56f}, {1.9f,1.31f,.58f,.37f,0,.548f},
                       {2.42f,1.285f,.579f,.405f,0,.513f}, {2.92f,1.26f,.562f,.421f,0,.471f},
                       {3.18f,1.246f,.536f,.423f}, {3.30f,1.25f,.503f,.394f},
                       {3.36f,1.25f,.454f,.352f}}, kWhite,24,&canopy);
            for (float side : {-1.f,1.f}) {
                const float x=side*.309f;
                tube(out,{{3.354f,1.278f,.107f,.090f,x},{3.376f,1.278f,.103f,.085f,x}},kGrey,16);
                tube(out,{{3.375f,1.278f,.091f,.073f,x},{3.379f,1.278f,.090f,.072f,x}},kDark,16);
                for (float y:{1.251f,1.295f})
                    rod(out,{x-.079f,y,3.383f},{x+.079f,y,3.383f},.005f,kGrey);
            }
            constexpr float tipStart = 5.0f / 5.5f;
            const glm::vec2 tipSection(5.0f, glm::mix(2.2f, 2.25f, tipStart));
            const glm::vec2 tipChord = glm::mix(glm::vec2(0.85f, -0.75f), glm::vec2(0.75f, -0.55f), tipStart);
            const float tipThickness = glm::mix(0.16f, 0.1f, tipStart);
            panel(out, {{0.0f, 2.2f}, tipSection, {0.85f, -0.75f}, tipChord, 0.16f, tipThickness}, kWhite);
            panel(out, {tipSection, {5.5f, 2.25f}, tipChord, {0.75f, -0.55f}, tipThickness, 0.1f}, kRed);
            for (const float x : {1.0f, -1.0f}) rod(out, {x * 0.5f, 1.0f, 0.1f}, {x * 2.7f, 2.12f, 0.1f}, 0.04f, kWhite);
            panel(out, {{0.0f, 1.6f}, {1.7f, 1.6f}, {-3.6f, -4.6f}, {-3.8f, -4.5f}, 0.08f, 0.06f}, kWhite);
            panel(out, {{0.0f, 1.75f}, {0.0f, 2.85f}, {-3.3f, -4.65f}, {-4.1f, -4.75f}, 0.1f, 0.08f, true}, kRed, false);
            break;
        }
    }

    if (!detailed) for (auto& vertex:out)
        if (vertex.material==std::uint32_t(Material::CarGlass)) vertex.windowId=0;

    MeshBuilder cockpit(out);
    const bool fighter = c == Craft::Fighter, jet = c == Craft::Jet;
    const float floor = fighter ? 1.57f : jet ? 1.40f : helicopter(c) ? 0.82f : 0.95f;
    const float back = eye.z - (fighter ? .78f : jet ? .48f : .65f);
    const float front = eye.z + (fighter || jet ? 1.28f : 1.12f);
    const float width = jet ? .48f : twinSeat ? panelWidth : spec.hullHalf.x * (fighter ? .45f : .60f);
    if (detailed) flight_deck::small(out,c,eye,floor,brow);
    cockpit.surface = {Material::Cloth, {0.24f, 0.25f, 0.26f}};
    const bool prop=c==Craft::Cessna;
    if (!prop) cockpit.box({0, floor, (front + back) * .5f}, {width, .045f, (front - back) * .5f});
    cockpit.surface = kDark;
    for (const float z : {back, front}) {
        if (detailed && z==back) continue;
        const float top = eye.y - (z == front ? .32f : .07f);
        if (prop) cockpit.box({0,1.41f,z},{.335f,z==back ? .325f : .22f,.028f});
        else cockpit.box({0, (floor + top) * .5f, z}, {width, (top - floor) * .5f, .045f});
    }
    for (const float side : {-1.0f, 1.0f}) {
        if (!prop) cockpit.box({side * width, floor + .20f, (front + back) * .5f}, {.035f, .20f, (front - back) * .5f});
        if (detailed) {
            cockpit.surface = kMetal;
            for (int i = 0; i < 5; ++i)
                cockpit.box({side * (width - .055f), floor + .44f, eye.z + .16f + .06f * float(i)}, {.012f, .022f, .012f});
            cockpit.surface = kDark;
        }
    }
    const Surface cushion{Material::Cloth, {0.15f, 0.17f, 0.19f}};
    const bool solo = fighter || c == Craft::Ultralight;
    for (const float x : {solo ? 0.f : -.22f, solo ? 0.f : .22f}) {
        cockpit.surface = cushion;
        cockpit.box({x, floor + .20f, eye.z - .09f}, {.16f, .10f, .23f});
        cockpit.box({x, floor + .40f, eye.z - .29f}, {.16f, .25f, .06f});
        if (solo) break;
    }
    if (detailed) {
        cockpit.surface = kDark;
        cockpit.box({eye.x, floor + .38f, panelZ - .27f}, {.028f, .18f, .028f});
        cockpit.box({eye.x, floor + .56f, panelZ - .31f}, {.13f, .027f, .025f});
        cockpit.surface = {Material::Lamp, {.14f, .29f, .20f}};
        const float screenX = twinSeat ? eye.x-.315f : eye.x;
        cockpit.box({screenX, eye.y - .28f, panelZ - .123f}, {.062f, .048f, .004f});
        if (twinSeat) {
            cockpit.surface = {Material::Lamp,{.35f,.86f,.69f}};
            for (int i=0;i<5;++i)
                cockpit.box({screenX-.012f,eye.y-.25f-.014f*i,panelZ-.129f},{.025f+.004f*i,.002f,.001f});
        }
    }
    cockpit.surface = kDark;
    cockpit.box({0.0f, eye.y - 0.29f, panelZ}, {panelWidth, 0.13f, 0.12f});
    cockpit.surface = {Material::TrimPaint, {0.15f, 0.16f, 0.17f}};
    cockpit.box({0.0f, eye.y - 0.175f, panelZ - 0.018f}, {panelWidth, 0.016f, 0.134f});
    for (int i = -1; i <= 1; ++i) {
        const glm::vec3 centre(eye.x * (twinSeat ? 1.f : .5f) + float(i) * 0.095f, eye.y - 0.25f, panelZ - 0.124f);
        const auto point = [centre](float angle, float radius) {
            return centre + glm::vec3(std::cos(angle), std::sin(angle), 0.0f) * radius;
        };
        constexpr int segments = 16;
        for (int segment = 0; segment < segments; ++segment) {
            constexpr float step = 2.0f * std::numbers::pi_v<float> / segments;
            const float a = float(segment) * step, b = a + step;
            const glm::vec3 inside = centre + glm::vec3(0, 0, 1), inset(0, 0, 0.001f);
            tri(out, centre, point(a, 0.037f), point(b, 0.037f), inside, kGrey);
            tri(out, centre - inset, point(a, 0.031f) - inset, point(b, 0.031f) - inset, inside, kDark);
        }
        cockpit.surface = i == 0 ? kRed : kWhite;
        const glm::vec3 front(0, 0, 0.004f);
        tri(out, centre + glm::vec3(-0.002f, 0, 0) - front, centre + glm::vec3(0.002f, 0, 0) - front,
            point(1.35f + float(i) * 0.4f, 0.022f) - front, centre, cockpit.surface);
    }
    return out;
}

std::vector<Vertex> craftProp(Craft c) {
    Out out;
    if (helicopter(c)) {
        const glm::vec3 hub = craftSpec(c).prop;
        tube(out, {{hub.z - 0.25f, hub.y, 0.25f, 0.1f}, {hub.z + 0.25f, hub.y, 0.25f, 0.1f}}, kMetal, 10);
        for (const float s : {1.0f, -1.0f})
            hexa(out, {hub + glm::vec3(s * 0.2f, -0.02f, -0.15f), hub + glm::vec3(s * kRotorRadius, -0.02f, -0.12f), hub + glm::vec3(s * kRotorRadius, -0.02f, 0.12f),
                       hub + glm::vec3(s * 0.2f, -0.02f, 0.15f), hub + glm::vec3(s * 0.2f, 0.03f, -0.15f), hub + glm::vec3(s * kRotorRadius, 0.02f, -0.12f),
                       hub + glm::vec3(s * kRotorRadius, 0.02f, 0.12f), hub + glm::vec3(s * 0.2f, 0.03f, 0.15f)},
                 Surface{Material::Aluminum, {0.12f, 0.12f, 0.13f}});
        return out;
    }
    if (c==Craft::Bomber) return bomber::prop(craftSpec(c).prop);
    if (!propPlane(c)) return out;
    const glm::vec3 hub = craftSpec(c).prop;
    tube(out, {{hub.z - 0.15f, hub.y, 0.2f, 0.2f}, {hub.z + 0.1f, hub.y, 0.16f, 0.16f}, {hub.z + 0.3f, hub.y, 0.04f, 0.04f}}, kRed, 10);
    for (const float s : {1.0f, -1.0f})
        hexa(out, {hub + glm::vec3(0.0f, s * 0.1f, -0.03f), hub + glm::vec3(0.0f, s * 0.95f, -0.02f), hub + glm::vec3(0.08f * s, s * 0.95f, -0.02f),
                   hub + glm::vec3(0.1f * s, s * 0.1f, -0.03f), hub + glm::vec3(0.0f, s * 0.1f, 0.03f), hub + glm::vec3(0.0f, s * 0.95f, 0.02f),
                   hub + glm::vec3(0.08f * s, s * 0.95f, 0.02f), hub + glm::vec3(0.1f * s, s * 0.1f, 0.03f)},
             Surface{Material::Aluminum, {0.15f, 0.15f, 0.15f}});
    return out;
}

std::vector<Vertex> craftGear(Craft c) {
    Out out;
    const CraftSpec s = craftSpec(c);
    if (c == Craft::Bomber) return bomber::gear(s);
    if (c == Craft::Widebody) return widebody::gear(s);
    if (helicopter(c)) {
        for (const float side : {1.0f, -1.0f}) {
            const float x = side * s.mainL.x;
            rod(out, {x, 0.05f, -1.4f}, {x, 0.05f, 1.6f}, 0.05f, kMetal);
            rod(out, {x, 0.05f, 1.6f}, {x, 0.3f, 2.0f}, 0.05f, kMetal);
            for (const float z : {1.0f, -0.9f}) rod(out, {x, 0.05f, z}, {side * 0.55f, 0.85f, z}, 0.04f, kMetal);
        }
        return out;
    }
    const float top = c == Craft::Ultralight ? 1.11f :
                      c == Craft::Cessna ? .85f : c == Craft::Jet ? .9f : 1.15f;
    for (int i = 0; i < kCraftWheels; ++i) {
        const glm::vec3 axle = craftWheel(s, i).axle();
        const float mount = c == Craft::Ultralight ? .28f : .5f;
        const float inboard = i == 0 ? 0.0f : i == 1 ? mount : -mount;
        const bool propMain=c==Craft::Cessna && i!=0;
        rod(out, {propMain ? .74f*inboard : inboard, propMain ? 1.09f : top, axle.z}, axle, 0.05f, kMetal);
    }
    return out;
}

CraftWheel craftWheel(const CraftSpec& s, int index) {
    if (index == 0) return {s.nose, s.wheelR * 0.8f, s.bogies ? .17f : .08f, s.bogies ? 2 : 1};
    glm::vec3 contact = s.mainL;
    if (index == 2) contact.x = -contact.x;
    return {contact, s.wheelR, s.bogies ? .225f : .1f, s.bogies ? 6 : 1};
}

std::vector<Vertex> craftTyre(const CraftWheel& tyre) {
    Out out;
    for (int i=0;i<tyre.tyres;++i) {
        wheel(out, tyre.centre(i), tyre.radius, tyre.halfWidth, tyre.tyres>1 ? 20 : 10);
        if (tyre.tyres>1) {
            const auto first=out.size();
            wheel(out, tyre.centre(i), tyre.radius*.53f, tyre.halfWidth+.018f, 16);
            for (auto k=first;k<out.size();++k) {
                out[k].material=std::uint32_t(Material::Aluminum);
                out[k].color=kMetal.tint;
            }
        }
    }
    return out;
}

}                  

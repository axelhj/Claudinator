#include "gen/train.hpp"

#include "gen/shapes.hpp"
#include "gen/service_letters.hpp"
#include "mesh.hpp"

#include <cmath>

namespace gen {

namespace {

const Surface kBody{Material::CarPaint, {0.95f, 0.95f, 0.95f}};
const Surface kStripe{Material::TrimPaint, {0.75f, 0.08f, 0.07f}};
const Surface kWindow{Material::Glass, {0.12f, 0.14f, 0.17f}};
const Surface kDoor{Material::TrimPaint, {0.55f, 0.56f, 0.58f}};
const Surface kUnder{Material::TrimPaint, {0.28f, 0.29f, 0.3f}};
const Surface kBogieS{Material::Rubber, {0.1f, 0.1f, 0.1f}};
const Surface kMetal{Material::Aluminum, {0.55f, 0.56f, 0.58f}};
const Surface kLamp{Material::Lamp, {1.0f, 0.95f, 0.8f}};

constexpr float kCy = 2.45f, kRx = 1.45f, kRy = 1.55f;                       

                                                                   
float sideAt(float y) {
    const float t = (y - kCy) / kRy;
    return kRx * std::sqrt(std::max(0.0f, 1.0f - t * t)) + 0.015f;
}

                                                                                          
void band(Out& out, float z0, float z1, float y0, float y1, const Surface& s) {
    for (const float side : {1.0f, -1.0f}) {
        const float x0 = side * sideAt(y0), x1 = side * sideAt(y1), t = side * 0.04f;
        hexa(out, {glm::vec3(x0, y0, z0), {x0, y0, z1}, {x1, y1, z1}, {x1, y1, z0},
                   {x0 + t, y0, z0}, {x0 + t, y0, z1}, {x1 + t, y1, z1}, {x1 + t, y1, z0}}, s);
    }
}

                                                                                     
void underframe(Out& out, float zBack, float zFront,bool local=false) {
    hexa(out, {glm::vec3(1.3f, 0.75f, zFront), {1.3f, 0.75f, zBack}, {-1.3f, 0.75f, zBack}, {-1.3f, 0.75f, zFront},
               {1.3f, 1.3f, zFront}, {1.3f, 1.3f, zBack}, {-1.3f, 1.3f, zBack}, {-1.3f, 1.3f, zFront}}, kUnder);
    for (const float z : {-kBogie, kBogie}) {
        hexa(out, {glm::vec3(1.15f, 0.3f, z + 1.7f), {1.15f, 0.3f, z - 1.7f}, {-1.15f, 0.3f, z - 1.7f}, {-1.15f, 0.3f, z + 1.7f},
                   {1.15f, 0.8f, z + 1.7f}, {1.15f, 0.8f, z - 1.7f}, {-1.15f, 0.8f, z - 1.7f}, {-1.15f, 0.8f, z + 1.7f}}, kBogieS);
        for (const float dz : {-1.25f, 1.25f})
            for (const float x : {0.76f, -0.76f}) wheel(out, {x, 0.45f, z + dz}, 0.45f, 0.07f);
    }
    if (local) return;
    band(out, zBack + 0.3f, zFront - 0.3f, 1.62f, 1.84f, kStripe);
    for (const float z : {-kDoorZ, kDoorZ}) band(out, z - 0.5f, z + 0.5f, 1.3f, 3.4f, kDoor);
}

}              

std::vector<Vertex> trainCar(bool pantograph) {
    Out out;
    const float e = kCarLength * 0.5f;
    tube(out, {{-e, kCy, kRx - 0.07f, kRy - 0.05f}, {-e + 0.25f, kCy, kRx, kRy}, {e - 0.25f, kCy, kRx, kRy}, {e, kCy, kRx - 0.07f, kRy - 0.05f}},
         kBody, 18);
    underframe(out, -e + 0.5f, e - 0.5f);
    band(out, -kDoorZ + 0.8f, kDoorZ - 0.8f, 2.6f, 3.2f, kWindow);
    if (pantograph) {
        hexa(out, {glm::vec3(0.6f, 3.95f, 2.0f), {0.6f, 3.95f, -2.0f}, {-0.6f, 3.95f, -2.0f}, {-0.6f, 3.95f, 2.0f},
                   {0.6f, 4.15f, 2.0f}, {0.6f, 4.15f, -2.0f}, {-0.6f, 4.15f, -2.0f}, {-0.6f, 4.15f, 2.0f}}, kUnder);
        rod(out, {0.0f, 4.15f, -1.2f}, {0.0f, 5.0f, 0.2f}, 0.04f, kMetal);
        rod(out, {0.0f, 5.0f, 0.2f}, {0.0f, 5.55f, -0.8f}, 0.03f, kMetal);
        rod(out, {0.8f, 5.6f, -0.8f}, {-0.8f, 5.6f, -0.8f}, 0.04f, kMetal);                        
    }
    return out;
}

// A short two-ended diesel multiple unit. Each half is a cab car,
// with a blunt sloped windscreen and the doors behind the driver.
std::vector<Vertex> localCab(bool detailed) {
    Out out;
    underframe(out,-12.f,11.65f,true);
    MeshBuilder m(out);
    const Surface red{Material::CarPaint,{.76f,.059f,.035f}};
    const Surface cream{Material::CarPaint,{.89f,.85f,.73f}};
    const Surface dark{Material::Rubber,{.025f,.033f,.04f}};
    const auto box=[&](Surface s,glm::vec3 at,glm::vec3 half) {
        m.surface=s;
        m.box(at,half);
    };
    box(red,{0,1.56f,-.19f},{1.43f,.51f,12.25f});
    box(cream,{0,2.71f,-1.62f},{1.41f,.637f,10.8f});
    box(red,{0,3.54f,-.48f},{1.415f,.186f,11.95f});
    box(kUnder,{0,3.83f,-1.1f},{1.26f,.108f,11.1f});
    for (float z:{-5.8f,3.9f}) {
        box(kMetal,{0,4.04f,z},{.96f,.12f,1.85f});
        for (int i=-5;i<=5;++i) box(dark,{0,4.166f,z+.27f*i},{.82f,.01f,.045f});
    }
    const auto glass=detailed ? Surface{Material::CarGlass,{.49f,.65f,.7f}} : kWindow;
    for (float s:{-1.f,1.f}) {
        box(cream,{1.39f*s,2.71f,10.31f},{.025f,.637f,1.13f});
        box(kWindow,{1.417f*s,2.76f,10.24f},{.018f,.46f,.83f});
        box(cream,{1.4f*s,1.23f,-.19f},{.038f,.066f,12.21f});
        for (float z:{-kDoorZ,kLocalCabDoor}) {
            box(dark,{1.425f*s,2.32f,z},{.022f,1.02f,.79f});
            for (float side:{-1.f,1.f}) {
                box(cream,{1.447f*s,2.32f,z+side*.375f},{.017f,.996f,.36f});
                box(kWindow,{1.467f*s,2.73f,z+side*.375f},{.012f,.43f,.29f});
            }
            box(kMetal,{1.435f*s,1.28f,z},{.062f,.034f,.77f});
        }
        for (int j=0;j<8;++j) {
            const float z=-8.84f+2.118f*j;
            box(dark,{1.417f*s,2.753f,z},{.019f,.535f,.94f});
            box(kWindow,{1.44f*s,2.753f,z},{.018f,.493f,.887f});
            box(kMetal,{1.46f*s,3.012f,z},{.007f,.011f,.89f});
        }
        m.surface=glass;
        m.beam({s>0 ? .032f : -1.32f,2.08f,12.057f},{s>0 ? .032f : -1.32f,3.35f,11.46f},
               {1.288f,0,0},{0,0,.026f});
        m.surface=red;
        m.beam({s<0 ? -1.415f : 1.31f,2.05f,12.f},{s<0 ? -1.415f : 1.31f,3.37f,11.39f},
               {.105f,0,0},{0,0,.086f});
        box(dark,{s*.97f,1.78f,12.074f},{.34f,.134f,.044f});
        box(kLamp,{s*.978f,1.81f,12.124f},{.248f,.063f,.014f});
    }
    m.surface=dark;
    m.beam({-.032f,2.065f,12.04f},{-.032f,3.36f,11.44f},{.064f,0,0},{0,0,.062f});
    box(dark,{0,1.1f,12.27f},{.315f,.19f,.21f});
    box(dark,{0,3.55f,11.476f},{.71f,.146f,.023f});
    const Surface amber{Material::Lamp,{1.f,.55f,.09f}};
    m.surface=amber;
    lettering::text(m,Frame{},0,3.55f,11.507f,"LOCAL",.187f,false);
    // Laminated windscreen with two blades parked at the lower edge.
    for(float side:{-1.f,1.f}) {
        const auto windshield=[&](float x,float y) {
            return glm::vec3(side*x,y,12.113f-(y-2.08f)*.47f);
        };
        rod(out,windshield(.18f,2.095f),windshield(.79f,2.257f),.018f,dark);
        rod(out,windshield(.29f,2.225f),windshield(1.184f,2.30f),.024f,dark);
        box(cream,{side*1.14f,1.59f,12.08f},{.199f,.036f,.029f});
        box(dark,{side*1.12f,1.15f,12.09f},{.226f,.078f,.143f});
        box(kMetal,{side*1.12f,1.15f,12.24f},{.188f,.055f,.029f});
        box(kUnder,{side*.51f,1.176f,12.136f},{.114f,.11f,.087f});
        rod(out,{side*.48f,1.20f,12.19f},{side*.37f,.95f,12.31f},.036f,dark);
        box(cream,{side*1.422f,3.488f,-.5f},{.011f,.027f,11.93f});
        for(float z:{-kDoorZ,kLocalCabDoor}) {
            box(amber,{1.485f*side,2.025f,z+.14f},{.026f,.049f,.045f});
            box(kUnder,{1.428f*side,1.119f,z},{.083f,.054f,.74f});
            for(float q:{-.85f,.85f}) box(kMetal,{side*1.437f,1.847f,z+q},{.035f,.43f,.024f});
        }
        for(float z:{-kBogie,kBogie}) {
            box(kUnder,{side*1.153f,.659f,z},{.089f,.174f,1.695f});
            for(float j:{-1.25f,1.25f}) {
                box(dark,{side*1.226f,.45f,z+j},{.076f,.182f,.181f});
                box(kMetal,{side*1.31f,.456f,z+j},{.039f,.1f,.113f});
            }
            box(dark,{side*1.187f,.58f,z},{.064f,.162f,.571f});
        }
    }
    for(int i=-2;i<=2;++i) box(dark,{0,1.746f+i*.054f,12.075f},{.452f,.013f,.02f});
    box(kMetal,{0,1.1f,12.487f},{.243f,.126f,.029f});
    box(dark,{0,1.1f,12.526f},{.138f,.063f,.027f});
    if (detailed) {
        box(kUnder,{0,2.06f,11.32f},{1.16f,.12f,.45f});
        box(kUnder,{0,2.76f,9.23f},{1.38f,.79f,.034f});
        box(kUnder,{.45f,2.11f,10.77f},{.31f,.09f,.29f});
        for (float x:{-.12f,.36f,.84f})
            box({Material::Lamp,{.08f,.51f,.69f}},{x,2.19f,11.22f},{.185f,.012f,.124f});
        rod(out,{.75f,2.15f,10.95f},{.75f,2.40f,10.88f},.036f,kMetal);
    }
    return out;
}

std::vector<Vertex> trainHead(bool detailed) {
    Out out;
    const float e = kCarLength * 0.5f;
    const Canopy windscreen{6.5f, 9.5f, {Material::CarGlass, {0.65f, 0.73f, 0.78f}}};
    tube(out, {{-e, kCy, kRx - 0.07f, kRy - 0.05f}, {-e + 0.25f, kCy, kRx, kRy}, {3.0f, kCy, kRx, kRy}, {6.5f, 2.2f, 1.36f, 1.3f},
               {9.5f, 1.85f, 1.02f, 0.86f}, {11.5f, 1.52f, 0.58f, 0.46f}, {12.5f, 1.38f, 0.1f, 0.1f}},
         kBody, 18, detailed ? &windscreen : nullptr);
    underframe(out, -e + 0.5f, 6.0f);
    band(out, -kDoorZ + 0.8f, 2.2f, 2.6f, 3.2f, kWindow);
                                                                 
    if (!detailed) hexa(out, {glm::vec3(1.1f, 3.55f, 4.0f), {0.95f, 3.0f, 7.0f}, {-0.95f, 3.0f, 7.0f}, {-1.1f, 3.55f, 4.0f},
               {1.1f, 3.66f, 4.05f}, {0.95f, 3.1f, 7.05f}, {-0.95f, 3.1f, 7.05f}, {-1.1f, 3.66f, 4.05f}}, kWindow);
    for (const float x : {0.5f, -0.5f})
        hexa(out, {glm::vec3(x - 0.15f, 1.45f, 11.2f), {x + 0.15f, 1.45f, 11.2f}, {x + 0.15f, 1.6f, 11.2f}, {x - 0.15f, 1.6f, 11.2f},
                   {x - 0.15f, 1.43f, 11.42f}, {x + 0.15f, 1.43f, 11.42f}, {x + 0.15f, 1.58f, 11.38f}, {x - 0.15f, 1.58f, 11.38f}}, kLamp);
    band(out, 6.0f, 11.0f, 1.62f, 1.84f, kStripe);
    if (detailed) {
        MeshBuilder cab(out);
        cab.surface = kUnder;
        cab.box({0, 1.48f, 6.26f}, {1.0f, .06f, 2.04f});
        cab.box({0, 1.95f, 4.8f}, {.97f, .59f, .06f});
        cab.box({0, 2.08f, 6.92f}, {.91f, .14f, .28f});
        cab.surface = {Material::Cloth, {.24f, .27f, .30f}};
        cab.box({.42f, 1.78f, 5.72f}, {.23f, .10f, .24f});
        cab.box({.42f, 2.02f, 5.52f}, {.23f, .31f, .075f});
        cab.surface = kMetal;
        cab.beam({.42f, 2.18f, 6.79f}, {.46f, 2.35f, 6.75f}, {.038f, 0, 0}, {0, 0, .035f});
        cab.surface = {Material::Lamp, {.10f, .25f, .23f}};
        for (const float x : {-.31f, .05f, .48f}) cab.box({x, 2.23f, 6.98f}, {.108f, .007f, .079f});
    }
    return out;
}

}                  

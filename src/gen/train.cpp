#include "gen/train.hpp"

#include "gen/shapes.hpp"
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

                                                                                     
void underframe(Out& out, float zBack, float zFront) {
    hexa(out, {glm::vec3(1.3f, 0.75f, zFront), {1.3f, 0.75f, zBack}, {-1.3f, 0.75f, zBack}, {-1.3f, 0.75f, zFront},
               {1.3f, 1.3f, zFront}, {1.3f, 1.3f, zBack}, {-1.3f, 1.3f, zBack}, {-1.3f, 1.3f, zFront}}, kUnder);
    for (const float z : {-kBogie, kBogie}) {
        hexa(out, {glm::vec3(1.15f, 0.3f, z + 1.7f), {1.15f, 0.3f, z - 1.7f}, {-1.15f, 0.3f, z - 1.7f}, {-1.15f, 0.3f, z + 1.7f},
                   {1.15f, 0.8f, z + 1.7f}, {1.15f, 0.8f, z - 1.7f}, {-1.15f, 0.8f, z - 1.7f}, {-1.15f, 0.8f, z + 1.7f}}, kBogieS);
        for (const float dz : {-1.25f, 1.25f})
            for (const float x : {0.76f, -0.76f}) wheel(out, {x, 0.45f, z + dz}, 0.45f, 0.07f);
    }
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

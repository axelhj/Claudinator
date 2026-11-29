#include "gen/train.hpp"

#include "gen/shapes.hpp"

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

constexpr float kCy = 2.45f, kRx = 1.45f, kRy = 1.55f;  // the body's section

// The body's half width at height y (the ellipse), a little proud.
float sideAt(float y) {
    const float t = (y - kCy) / kRy;
    return kRx * std::sqrt(std::max(0.0f, 1.0f - t * t)) + 0.015f;
}

// A thin plate on both sides from z0 to z1, y0 to y1, following the body's curve roughly.
void band(Out& out, float z0, float z1, float y0, float y1, const Surface& s) {
    for (const float side : {1.0f, -1.0f}) {
        const float x0 = side * sideAt(y0), x1 = side * sideAt(y1), t = side * 0.04f;
        hexa(out, {glm::vec3(x0, y0, z0), {x0, y0, z1}, {x1, y1, z1}, {x1, y1, z0},
                   {x0 + t, y0, z0}, {x0 + t, y0, z1}, {x1 + t, y1, z1}, {x1 + t, y1, z0}}, s);
    }
}

// What every car has: the skirt, the bogies and their wheels, the stripe, the doors.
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

}  // namespace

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
        rod(out, {0.8f, 5.6f, -0.8f}, {-0.8f, 5.6f, -0.8f}, 0.04f, kMetal);  // the bow on the wire
    }
    return out;
}

std::vector<Vertex> trainHead() {
    Out out;
    const float e = kCarLength * 0.5f;
    tube(out, {{-e, kCy, kRx - 0.07f, kRy - 0.05f}, {-e + 0.25f, kCy, kRx, kRy}, {3.0f, kCy, kRx, kRy}, {6.5f, 2.2f, 1.36f, 1.3f},
               {9.5f, 1.85f, 1.02f, 0.86f}, {11.5f, 1.52f, 0.58f, 0.46f}, {12.5f, 1.38f, 0.1f, 0.1f}},
         kBody, 18);
    underframe(out, -e + 0.5f, 6.0f);
    band(out, -kDoorZ + 0.8f, 2.2f, 2.6f, 3.2f, kWindow);
    // The windscreen over the nose, and the headlamps low on it.
    hexa(out, {glm::vec3(1.1f, 3.55f, 4.0f), {0.95f, 3.0f, 7.0f}, {-0.95f, 3.0f, 7.0f}, {-1.1f, 3.55f, 4.0f},
               {1.1f, 3.66f, 4.05f}, {0.95f, 3.1f, 7.05f}, {-0.95f, 3.1f, 7.05f}, {-1.1f, 3.66f, 4.05f}}, kWindow);
    for (const float x : {0.5f, -0.5f})
        hexa(out, {glm::vec3(x - 0.15f, 1.45f, 11.2f), {x + 0.15f, 1.45f, 11.2f}, {x + 0.15f, 1.6f, 11.2f}, {x - 0.15f, 1.6f, 11.2f},
                   {x - 0.15f, 1.43f, 11.42f}, {x + 0.15f, 1.43f, 11.42f}, {x + 0.15f, 1.58f, 11.38f}, {x - 0.15f, 1.58f, 11.38f}}, kLamp);
    band(out, 6.0f, 11.0f, 1.62f, 1.84f, kStripe);
    return out;
}

}  // namespace gen

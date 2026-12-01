// The car models' shapes (gen/car.cpp) and their smooth lofted bodies (gen/car_body.cpp).
// Side view: z along the car (front +z, the ends at ±length / 2), y up from the ground.
#pragma once

#include "gen/car.hpp"
#include "mesh.hpp"

namespace gen::car_detail {

struct Shape {
    float length, width;
    float wheelR, wheelbase;  // wheel radius, axle spacing (axles at ±wheelbase / 2)
    float sill;               // the body's underside
    float nose, belt, tail;   // the lower body's top at the front, along the cabin, at the back
    // The glasshouse (z): windscreen base and top, back light top and base; the roof's height.
    float wsBase, roofFront, roofRear, blBase;
    float roof;
    float tumble = 0.12f;     // its sides lean in this far from the belt to the roof
    float endRound = 0.38f;   // plan-view corner radius at the ends
    bool rearGlass = true;    // side windows behind the B pillar (a van has none)
    // A box van's box: between these z and heights (none if boxTo <= boxFrom), this much wider.
    float boxFrom = 0.0f, boxTo = 0.0f, boxBottom = 0.0f, boxTop = 0.0f, boxWiden = 0.0f;
    bool box() const { return boxTo > boxFrom; }
};
Shape shapeOf(Model m);

inline const Surface kPaint{Material::CarPaint}, kGlass{Material::Glass, {0.5f, 0.55f, 0.6f}};
// LOD 0's glass: see-through (pbr.frag), the interior behind it.
inline const Surface kClearGlass{Material::CarGlass, {0.5f, 0.55f, 0.6f}};
inline const Surface kRubber{Material::Rubber}, kMetal{Material::Aluminum};
inline constexpr float kInset = 0.12f;  // the glasshouse's sides stand this far in from the body's

// The loft's section at z (LOD 0: the arches in): underside, body top, glasshouse top, half width.
struct Section {
    float under, top, roof, halfWidth;
};
Section sectionAt(const Shape& s, float z);

// The cabin's lining (LOD 0): the loft again, a little inside it and facing in, between these
// z (door cards below the belt, the headliner above; no glass, no floor).
struct Lining {
    float from, to;
    Surface door, head;
};

// The front doors' span along the car (z): their back edge (the B pillar), the hinge edge.
struct DoorSpan {
    float from, to;
};
DoorSpan doorSpan(const Shape& s);
// LOD 0's front doors as parts: the loft's strips between the span's ends on each side (skin,
// window, lining) go to out[0] (+x, the driver's) and out[1] (-x) instead.
struct DoorSplit {
    std::vector<Vertex>* out[2];
};

// The lower body and glasshouse as one smooth loft (smooth normals): rounded in plan and in
// section, the cabin's sides leaning in; at LOD 0 wheel arches with flares cut into the sides.
// The underside (and so the arches' liners) is dark; windows are `glass` between painted
// pillars.
void loftBody(MeshBuilder& m, const Shape& s, int lod, Surface paint, Surface glass, const Lining* lining = nullptr,
              const DoorSplit* doors = nullptr);

// Where the cabin's parts stand (gen/car_interior.cpp). The driver sits at +x (on the left).
struct Cabin {
    float floor;       // the floor's top
    float seatTop;     // the front cushions' top
    float dash;        // the dashboard's back face (z)
    float frontBack;   // the front seat backs' foot (z)
    float seatX;       // the front seats' centres (±x)
    bool rear;         // a rear bench (else a bulkhead behind the front seats)
    float rearFront, rearBack;  // the bench's cushion (z); its back stands at rearBack
    float liningFrom;  // the lining's back end (z); it runs to the windscreen
    glm::vec3 wheel;   // the steering wheel's centre
};
Cabin cabinOf(const Shape& s);
inline constexpr float kWheelTilt = 0.42f;  // rad: the steering wheel's top leans forward
// Seats, dashboard, console, mirror and floor (LOD 0, inside the lining); the steering wheel
// too unless `wheel` is false (a driven car turns its own).
void addInterior(MeshBuilder& m, const Shape& s, Model model, bool wheel);
// The steering wheel round its centre: the rim in the xy plane, the column along +z.
void addSteeringWheel(MeshBuilder& m);

}  // namespace gen::car_detail

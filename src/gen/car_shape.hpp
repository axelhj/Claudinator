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
inline const Surface kRubber{Material::Rubber}, kMetal{Material::Aluminum};
inline constexpr float kInset = 0.12f;  // the glasshouse's sides stand this far in from the body's

// The lower body and glasshouse as one smooth loft (smooth normals): rounded in plan and in
// section, the cabin's sides leaning in; at LOD 0 wheel arches with flares cut into the sides.
// The underside (and so the arches' liners) is dark; windows are glass between painted pillars.
void loftBody(MeshBuilder& m, const Shape& s, int lod, Surface paint);

}  // namespace gen::car_detail

#pragma once

#include "gen/car.hpp"

#include <cmath>

namespace gen {

// Fit the plane beneath all four tyre patches. With yaw * pitch * roll the
// front slope is -tan(pitch), the transverse slope tan(roll)/cos(pitch).
template<class Height>
void seatParkedCar(Plant& p,Height height) {
    const auto spec = carSpec(p.model);
    const double x = spec.track, z = spec.wheelbase*.5;
    const double lf = height(x,z), rf = height(-x,z), lr = height(x,-z), rr = height(-x,-z);
    const double pitch = -std::atan2((lf-lr)+(rf-rr),4.*z);
    p.pitch = float(pitch);
    p.roll = float(std::atan2(((lf-rf)+(lr-rr))*std::cos(pitch),4.*x));
    // Keep an isolated high wheel within suspension travel on uneven ground.
    const double twist = std::abs((lf-rf)-(lr-rr))*.25;
    p.pos.y = float((lf+rf+lr+rr)*.25 + std::max(0.,twist-.05));
}

} // namespace gen

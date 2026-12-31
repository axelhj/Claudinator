#pragma once

#include "gen/car.hpp"

#include <cmath>

namespace gen {

template<class Height>
void seatParkedCar(Plant& p,Height height) {
    const auto spec = carSpec(p.model);
    const double x = spec.track, z = spec.wheelbase*.5;
    const double lf = height(x,z), rf = height(-x,z), lr = height(x,-z), rr = height(-x,-z);
    const double pitch = -std::atan2((lf-lr)+(rf-rr),4.*z);
    p.pitch = float(pitch);
    p.roll = float(std::atan2(((lf-rf)+(lr-rr))*std::cos(pitch),4.*x));
    const double twist = std::abs((lf-rf)-(lr-rr))*.25;
    p.pos.y = float((lf+rf+lr+rr)*.25 + std::max(0.,twist-.05));
}

}

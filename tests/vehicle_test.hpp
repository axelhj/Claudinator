#pragma once

#include "vehicle.hpp"

namespace vehicle_test {

// Flat 400 x 400 m floor at y = 0 round the origin (cells -1..0).
inline void floor(phys::World& w) {
    for (int cx : {-1, 0})
        for (int cz : {-1, 0}) {
            gen::CellColliders c;
            c.cell = {cx, cz};
            c.triangles = {{0, 0, 0}, {0, 0, 256}, {256, 0, 0}, {256, 0, 0}, {0, 0, 256}, {256, 0, 256}};
            w.addStatic(c);
        }
}

inline void run(phys::World& w, phys::Vehicle& v, const phys::DriveInput& in, float seconds) {
    for (int i = 0; i < int(seconds / phys::World::kStep); ++i) {
        v.drive(in, phys::World::kStep);
        w.step();
        v.afterStep();
    }
}

}  // namespace vehicle_test

#pragma once

#include <glm/glm.hpp>

#include <cstdint>

namespace terrain::desert {

// A gradual windward ramp, then a short, steep lee face. Rounded crests
// avoid the pinched triangles and hard ride of a literal sawtooth wave.
double slipFace(double phase);

double relief(std::uint64_t seed,glm::dvec2 p,double shore,double height,double mask);

glm::dvec3 mapTint(double height,double slope);

}

#pragma once

#include "neighbourhood.hpp"

#include <unordered_map>

namespace town {

// Temporary index for dense point queries during the road survey. The
// underlying neighbourhood vector must stay fixed for the survey.
class HoodLookup {
public:
    HoodLookup(const terrain::Island& land,const std::vector<Neighbourhood>& hoods);

    // Matches the owner reported by hoodAt, with the option to exclude
    // green belts. The exact distance to a distant town is not needed.
    int owner(glm::dvec2 p,bool includeGreen=true) const;

private:
    static glm::ivec2 bin(glm::dvec2 p) { return glm::ivec2(glm::floor(p/512.)); }
    const terrain::Island& land_;
    const std::vector<Neighbourhood>& hoods_;
    std::unordered_map<std::uint64_t,std::vector<std::size_t>> bins_;
};

} // namespace town

#pragma once
#include "neighbourhood.hpp"
#include <array>
#include <optional>

namespace town {

// Neighbourhoods and their streets are surveyed on the original coastline.
// Keep that survey in a local basin if new continental foothills would
// otherwise rise through the streets. Remote hills retain their full relief.
inline void extendMainland(terrain::Island& land,const std::vector<Neighbourhood>& hoods) {
    using Point=glm::dvec2;
    static constexpr std::array<Point,9> offsets{{
        {0.,0.},{1.,0.},{0.,1.},{-1.,0.},{0.,-1.},
        {.707,.707},{-.707,.707},{-.707,-.707},{.707,-.707}
    }};
    struct Site {
        Point centre;
        double radius;
        std::array<double,offsets.size()> original{};
        Point at(std::size_t k) const { return centre+radius*offsets[k]; }
    };
    std::vector<Site> coast;
    if (land.planetary() && !land.desert()) for (const auto& h:hoods) {
        if (land.shore(h.centre)>3200.+2.*h.reach) continue;
        auto& site=coast.emplace_back(Site{h.centre,h.reach});
        for (std::size_t k=0;k<offsets.size();++k) site.original[k]=land.sample(site.at(k)).height;
    }
    land.extendMainland();
    std::optional<terrain::Watershed> protectedSites;
    for (const auto& site:coast) {
        for (std::size_t k=0;k<offsets.size();++k) {
            if (land.sample(site.at(k)).height-site.original[k]<40.) continue;
            if (!protectedSites) protectedSites=land.watershed();
            protectedSites->protectBasin(site.centre,site.radius);
            break;
        }
    }
    if (protectedSites) land.setWatershed(std::move(*protectedSites));
}
}

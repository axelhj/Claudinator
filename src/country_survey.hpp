#pragma once

#include "country_roads.hpp"

namespace town {

inline std::vector<glm::dvec2> permanentApproaches(const RoadNet& net,glm::dvec2 at) {
    std::vector<glm::dvec2> directions;
    for (std::size_t k=0;k<net.roads.size();++k) {
        if (!net.near(k,at,1.)) continue;
        const auto& line=net.roads[k].pts;
        for (std::size_t i=0;i<line.size();++i) if (line[i]==at) {
            if (i && line[i-1]!=at) directions.push_back(glm::normalize(line[i-1]-at));
            if (i+1<line.size() && line[i+1]!=at) directions.push_back(glm::normalize(line[i+1]-at));
        }
    }
    return directions;
}

struct CountryRoads::Survey {
    std::once_flag surveyed, proposed, selected, routed, linked, settled, checked;
    std::atomic<int> outlet{0};
    std::optional<CountryPad> landing;
    std::shared_ptr<LayoutTile> homes;
    std::vector<glm::ivec2> neighbours;
    bool access = false;
    RoadNet published;
    bool connected = false;
    Junction junction;
    struct Offer {
        glm::ivec2 next;
        glm::dvec2 from, to;
        double cost;
    };
    std::vector<Offer> offers;
    std::vector<glm::ivec2> accepted;
    std::optional<glm::dvec2> tangent;
    bool spare=false;
    bool allows(glm::ivec2 cell) const {
        return std::find(accepted.begin(),accepted.end(),cell)!=accepted.end();
    }
    RoadNet routes;
    std::uint64_t used = 0;
};

}

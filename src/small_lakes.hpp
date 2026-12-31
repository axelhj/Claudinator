#pragma once

#include "ponds.hpp"

#include <optional>

namespace town { class Plan; struct Railway; }

namespace terrain {
class Island;

class SmallLakes {
    static constexpr int pitch=128;
    std::unordered_map<std::uint64_t,std::uint64_t> occupied_;
    std::uint64_t serial_,seed_;
    static glm::ivec2 square(glm::dvec2 p) { return glm::ivec2(glm::floor(p/double(pitch))); }
    static auto district(glm::ivec2 c) { return grid::pack(c.x>>3,c.y>>3); }
    static auto bit(glm::ivec2 c) { return std::uint64_t(1)<<((c.x&7)+8*(c.y&7)); }
    void protect(glm::dvec2 a,glm::dvec2 b,double buffer);
    static bool fit(const Island& land,Pond& lake);
    const Pond* query(const Island& land,glm::ivec2 square,glm::dvec2 point,double margin) const;

public:
    explicit SmallLakes(const town::Plan& plan,std::span<const town::Railway> otherExpress={});
    double shape(const Island& land,glm::dvec2 at,double ground) const;
    std::optional<Pond> at(const Island& land,glm::dvec2 p,double margin=0.) const;
    std::size_t bins() const { return occupied_.size(); }

    template<class Visit>
    void visit(const Island& land,glm::dvec2 origin,double size,Visit draw) const {
        const auto lo=square(origin),hi=square(origin+size-.001);
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) {
            if (const auto* lake=query(land,{x,z},origin,-1.)) {
                const auto copy=*lake;
                draw(copy);
            }
        }
    }
};

}

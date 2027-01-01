#pragma once

#include "grid.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace town { class Plan; struct Railway; }

namespace terrain {

struct QuarrySurface {
    double height;
    float exposed=0.f, track=0.f, face=0.f;
};

// Local +z leads in from the public road. The apron, bend, descending
// haul road and rock benches all use the same metre coordinates.
struct Quarry {
    using Point=glm::dvec2;
    std::uint64_t seed;
    Point centre, inward;
    double radius, depth, top, shoulder;
    int benches;
    bool hillside=false;

    Point right() const { return {inward.y,-inward.x}; }
    Point local(Point p) const { return {glm::dot(p-centre,right()),glm::dot(p-centre,inward)}; }
    Point world(Point q) const { return centre+right()*q.x+inward*q.y; }
    // A hillside working opens at yard level. Its depth measures the
    // straight wall up to the cap, not a descent below the entrance.
    double floor() const { return hillside ? top : top-depth; }
    static constexpr double compactRadius=168.;
    bool largeWedge() const { return hillside && radius>compactRadius; }
    double reach() const { return radius+110.; }
    double setback() const { return radius+92.; }
    static constexpr double turn=28., sweep=4.98;
    double rim() const { return .905*radius; }
    double toe() const { return .273*radius; }
    Point gate() const { return world({-turn,-setback()}); }
    Point bend(double fraction) const;
    Point ramp(double fraction) const;
    double rampHeight(double fraction) const;

    bool clearOf(Point p,double margin=0.) const;
    QuarrySurface surface(Point p,double natural) const;
};

class Quarries {
public:
    explicit Quarries(std::vector<Quarry> sites);
    std::span<const Quarry> all() const { return sites_; }
    const Quarry* near(glm::dvec2 p) const;
    const Quarry* nearCell(grid::CellCoord cell) const;
    double ground(glm::dvec2 p,double natural) const;

private:
    // The survey leaves kilometres between sites. Each covered kilometre
    // therefore needs only one index. Reject most samples with one bit.
    struct Tile { std::uint64_t key; std::size_t site; };
    static constexpr int pitch=1024, bits=16384;
    static_assert(pitch % int(grid::kCellSize)==0);
    static glm::ivec2 square(glm::dvec2 p) { return glm::ivec2(glm::floor(p/double(pitch))); }
    static unsigned bit(glm::ivec2 p) { return (unsigned(p.x)*613u+unsigned(p.y))&(bits-1); }
    std::array<std::uint64_t,bits/64> occupied_{};
    std::vector<Tile> tiles_;
    std::vector<Quarry> sites_;
};

std::shared_ptr<const Quarries> surveyQuarries(const town::Plan& plan,std::span<const town::Railway> express);

}

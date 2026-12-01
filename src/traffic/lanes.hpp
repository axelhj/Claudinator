// The lane graph of the plan's roads (pure, built once per seed). Right-hand traffic: each
// stretch of road between two nodes (junctions, where roads share a point, and road ends) has a
// lane each way, offset right of the centre line (on streets with kerbside parking, inside the
// parked cars), stopping short of the junctions. Links are lanes across a node: a bezier from
// each arriving lane to each leaving one (U-turns only at dead ends). A car follows lanes by
// arc length: lane -> link -> lane...
#pragma once

#include "grid.hpp"
#include "plan.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace traffic {

struct Lane {
    std::vector<glm::dvec2> pts;
    std::vector<double> at;  // arc length at each point
    std::vector<int> next;   // lanes that may follow (links after a road lane, a lane after a link)
    int node = -1;           // a road lane: the node it arrives at; a link: the node it crosses
    bool link = false;
    bool crossing = false;   // sidewalks: a link over a road
    float roadSide = 0.0f;   // sidewalks: +1 the road is right of travel, -1 left
    float speed = 10.0f;     // m/s
    double halfWidth = 4.5;  // half the road's carriageway (links: the widest arriving)
    int road = -1;           // the road it runs along (links: none)

    double length() const { return at.empty() ? 0.0 : at.back(); }
    glm::dvec2 point(double s) const;
    glm::dvec2 dir(double s) const;  // unit
};

struct Node {
    glm::dvec2 pos{0.0};
    int degree = 0;       // road lanes leaving it
    double radius = 0.0;  // lanes stop this far from pos
};

struct Lanes {
    std::vector<Lane> lanes;
    std::vector<Node> nodes;
    std::unordered_map<std::uint64_t, std::vector<int>> byCell;  // road lanes in each cell
    std::unordered_map<std::uint64_t, int> cars;  // cars wanted round each of those (carsAt)
    const town::Plan* plan = nullptr;  // built from (outlives the lanes); none in some tests

    // Height of the surface lane `lane` runs on at p (a viaduct's deck, or roadHeight); none
    // without a plan.
    std::optional<double> height(int lane, glm::dvec2 p) const;

    // The road lane nearest p heading roughly along `heading` (unit; zero = any); -1 if none
    // within maxDist. s = arc length of the nearest point.
    int nearest(glm::dvec2 p, glm::dvec2 heading, double maxDist, double& s) const;
    // Cars wanted round a player in cell c; -1 if unknown (no plan, no lanes).
    int carsAt(grid::CellCoord c) const {
        const auto it = cars.find(grid::key(c));
        return it == cars.end() ? -1 : it->second;
    }
};

// Cars wanted round p: the home town's downtown and offices busiest, its homes and works
// less, the other towns quieter, villages and the open road least.
int trafficAt(const town::Plan& plan, glm::dvec2 p);

// Lane offset from the centre line for a road of this kind and width.
double laneOffset(const town::Road& road);
// A streamed window copies only the roads selected for its graph. Indices for the base
// roads still refer to the full plan so viaduct heights agree with the mesh.
struct GraphRoads {
    GraphRoads(const town::Plan& plan, const town::RoadView* view);
    const std::vector<town::Road>& roads() const { return view_ ? local_ : base_; }
    int baseIndex(std::size_t road) const;
private:
    const std::vector<town::Road>& base_;
    bool view_;
    std::vector<town::Road> local_;
    std::vector<int> original_;
};

Lanes buildLanes(const town::Plan& plan, const town::RoadView* view = nullptr);

// Shared by the lane and sidewalk graphs (sidewalks.hpp).
// A road between two nodes: points [i0, i1] of roads[road].
struct Stretch {
    std::size_t road, i0, i1;
    int n0, n1;
};
// The nodes (pos and degree) and stretches of the road net.
void stretches(const std::vector<town::Road>& roads, std::vector<Node>& nodes, std::vector<Stretch>& out);
void measure(Lane& l);
// The polyline offset `d` right of travel (mitred), and with metres cut off each end.
std::vector<glm::dvec2> offsetLine(const std::vector<glm::dvec2>& p, double d);
std::vector<glm::dvec2> trimLine(const std::vector<glm::dvec2>& p, double from, double to);

}  // namespace traffic

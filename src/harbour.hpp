                                                               
#pragma once

#include "grid.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <vector>

namespace town {

struct Airfield;
struct Neighbourhood;
struct RoadNet;
struct Town;
class MetroLayout;
class Plan;

enum class HarbourKind { Terminal, Marina, Cargo, Iberian };
inline constexpr std::array<float, 4> kMarinaPiers{-52.0f, -19.0f, 17.0f, 52.0f};
inline constexpr int kMarinaBerthRows = 4;
constexpr float marinaFinger(int row) { return 29.5f + float(row) * 13.5f; }

struct Harbour {
    HarbourKind kind;
    glm::dvec2 shore, sea;                                               
    double halfWidth, yardDepth, deck;
    bool roadAccess = false;

    bool iberian() const { return kind == HarbourKind::Iberian; }
    bool terminal() const { return kind == HarbourKind::Terminal || cargo(); }
    bool cargo() const { return kind == HarbourKind::Cargo; }
    glm::dvec2 along() const { return {sea.y, -sea.x}; }
    glm::dvec2 at(double u, double v) const { return shore + u * along() + v * sea; }
    glm::dvec2 local(glm::dvec2 p) const {
        return {glm::dot(p - shore, along()), glm::dot(p - shore, sea)};
    }
    glm::dvec2 gate() const { return at(0.0, -yardDepth + 3.0); }
    bool covers(glm::dvec2 p, double margin = 0.0) const {
        const glm::dvec2 q = local(p);
        return std::abs(q.x) <= halfWidth + margin && q.y >= -yardDepth - margin && q.y <= 60.0 + margin;
    }
};

void levelHarbour(terrain::Island& land, const Harbour& h);
std::vector<Harbour> placeHarbours(terrain::Island& land, grid::Bounds bounds, const std::vector<Neighbourhood>& hoods,
                                  const std::vector<Airfield>& airfields, const std::vector<Town>& towns,
                                  const MetroLayout& metro);
void addPortCities(terrain::Island& land, grid::Bounds bounds, const std::vector<Neighbourhood>& hoods,
                   const std::vector<Town>& towns, std::vector<Airfield>& fields, std::vector<Harbour>& ports,
                   MetroLayout& metro, RoadNet& net);
void addCargoHarbours(const Plan& plan, terrain::Island& land, RoadNet& net, std::vector<Harbour>& ports);
void linkHarbours(RoadNet& net, const terrain::Island& land, std::vector<Harbour>& harbours,
                  const std::vector<Airfield>& fields);

}                   

#pragma once

#include "damage.hpp"
#include "fx/particles.hpp"
#include "gen/interior.hpp"

#include <unordered_map>
#include <unordered_set>
#include <utility>

class WorldSave;

namespace fire {

struct Pane {
    glm::vec3 centre, normal;
    float distance=0;
};

struct Building {
    grid::CellCoord cell;
    glm::dvec3 origin;
    glm::vec2 front;
    Structure view;
    std::vector<Pane> vents;
    struct Level { gen::Footprint bounds; float base, top; };
    std::vector<Level> levels;
    void indoorSources(std::vector<fx::Source>& out, glm::dvec3 focus, double now) const;
    std::size_t slot=0;
    double start=0.;
    float extent=0, nextFloor=0;
    bool catches=false, falls=false;
    // A falling roof and the remaining walls use the same local clock across streaming.
    double collapse=-1.;
    bool burst=false; // one-shot glass event, intentionally absent from checkpoints
    double bottleDelay=0.;
    glm::vec3 bottle{};

    glm::dvec3 world(glm::vec3 q) const;
    bool advance(double now);
    void sources(std::vector<fx::Source>& out, double now) const;
};

Building ignite(const gen::Placement& p, grid::CellCoord cell, glm::dvec3 at, double now, bool findWindows=true);

struct Tree {
    grid::CellCoord cell;
    Trunk trunk;
    glm::dvec3 at() const;
};

inline constexpr double kSnagAge=75., kEmberLife=190.;

struct Ember {
    Tree tree;
    double start;
    unsigned next=0;
};

class Scene {
    friend class ::WorldSave;
    std::unordered_set<std::uint64_t> saveDirty_;

public:
    bool summer=true;
    std::uint64_t revision() const { return revision_; }
    double seconds() const { return now_; }
    const Structure* state(grid::CellCoord c,std::uint64_t seed) const;
    const Cell* changes(grid::CellCoord c) const;
    void light(const gen::Placement& house,grid::CellCoord c,glm::dvec3 at,bool explosive=false,float reach=7.f);
    void light(const Tree& tree);
    void changed(grid::CellCoord c) { saveDirty_.insert(grid::key(c)); }
    void burnFence(grid::CellCoord cell,glm::vec2 midpoint);
    void breakDisplay(grid::CellCoord cell,int pane);
    void excavate(grid::CellCoord cell,const battle::Dugout& d,bool open);
    void demolish(grid::CellCoord cell,const gen::Placement& p);
    void impact(const gen::Placement& p,grid::CellCoord cell,glm::dvec2 at,float radius,bool destructive,float core=0.f,std::optional<double> altitude={});
    void scorch(grid::CellCoord cell,const Scorch& mark,bool destructive);
    bool hasGrove(grid::CellCoord c) const { return groves_.contains(grid::key(c)); }
    const std::vector<Trunk>* grove(grid::CellCoord c) const {
        const auto it=groves_.find(grid::key(c));
        return it!=groves_.end() && it->second.loaded ? &it->second.roots : nullptr;
    }
    void load(grid::CellCoord c,std::vector<Trunk> trees);
    void unload(grid::CellCoord c);
    void heat(glm::dvec3 at, double radius);
    void flame(glm::dvec3 start,glm::dvec3 end,double reach=.8);
    void update(double dt,glm::dvec3 focus,fx::Particles& particles,std::vector<fx::Source>& out,
                const terrain::Island* ground=nullptr);
    std::vector<Snapshot> takeUpdates();
    auto takeBottleBlasts() { return std::exchange(bottleBlasts_,{}); }
    const auto& active() const { return buildings_; }
    const auto& embers() const { return embers_; }
    bool shatter(gen::InteriorPlan& plan,grid::CellCoord cell) const;
private:
    struct Grove { std::vector<Trunk> roots; bool loaded=true; };
    std::uint64_t revision_=0;
    double now_=0.;
    std::unordered_map<std::uint64_t,Grove> groves_;
    std::unordered_map<std::uint64_t,Cell> changes_;
    std::vector<Building> buildings_;
    std::vector<glm::dvec3> bottleBlasts_;
    std::vector<Ember> embers_;
    std::vector<std::uint64_t> dirty_;
    Cell& edit(grid::CellCoord cell);
    void publish(const Building& fire);
    void spread(const Ember& e,double radius,bool creep);
};

}

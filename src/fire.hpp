#pragma once

#include "damage.hpp"
#include "rng.hpp"
#include "fire_neighbours.hpp"
#include "fx/particles.hpp"
#include "gen/interior.hpp"

#include <unordered_map>
#include <unordered_set>
#include <utility>

class WorldSave;

namespace fire {

class History;
enum class Transfer;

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
    void fragments(fx::Particles&,const Breach&) const;
    void collapseDust(fx::Particles&,Stage before=Stage::Ignition) const;
    void indoorSources(std::vector<fx::Source>& out, glm::dvec3 focus, double now) const;
    std::size_t slot=0;
    double start=0.;
    float extent=0, nextFloor=0;
    bool catches=false, falls=false, timber=false;
    town::Outline outline{};
    double collapse=-1.;
    bool burst=false; // one-shot debris event, intentionally absent from checkpoints
    bool floorBurst=false;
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

inline constexpr double kSnagAge=75., kEmberLife=540., kBushBurn=12.;
inline constexpr double kWildfireLife=5.*3600.;

struct Ember {
    Tree tree;
    double start=0.;
    unsigned next=0, inheritedSeconds=0;
    glm::vec3 contact{};
    double lastJet=-10.;
    bool winter=false;

    double remaining() const { return kWildfireLife-inheritedSeconds; }
    double lifetime() const {
        if (tree.trunk.shrub()) return std::min(remaining(),kBushBurn);
        const auto p=tree.trunk.base;
        const auto variation=rng::hash(grid::key(tree.cell),int(p.x*100.f),int(p.z*100.f))%241;
        return std::min(remaining(),(300.+variation)*(winter ? 1.5 : 1.));
    }
    bool jetSource(double now,glm::dvec3 focus,std::vector<fx::Source>& out) const {
        const double age=now-lastJet;
        if (age>=7. || now-start>=std::min(kSnagAge,lifetime())) return false;
        const auto at=tree.at()+glm::dvec3(contact);
        if (glm::distance(at,focus)>45.) return false;
        const float strength=1.f-glm::smoothstep(4.f,7.f,float(age));
        out.push_back({at,{},.52f*strength,1.35f*strength});
        return true;
    }
};

enum class Payload { Standard, Missile, Napalm, Bomb };

class Scene {
    friend class ::WorldSave;
    friend class History;
    std::unordered_set<std::uint64_t> saveDirty_, touched_, queued_;
    bool indexed_=false;

public:
    bool summer=true, winter=false;
    std::uint64_t revision() const { return revision_; }
    double seconds() const { return now_; }
    const Structure* state(grid::CellCoord c,std::uint64_t seed) const;
    const Cell* changes(grid::CellCoord c) const;
    void light(const gen::Placement& house,grid::CellCoord c,glm::dvec3 at,bool explosive=false,float reach=7.f,Payload payload=Payload::Standard);
    void light(const Tree& tree);
    void changed(grid::CellCoord c) {
        saveDirty_.insert(grid::key(c));
        if (indexed_) touched_.insert(grid::key(c));
    }
    void burnFence(grid::CellCoord cell,glm::vec2 midpoint);
    void breakDisplay(grid::CellCoord cell,int pane);
    void excavate(grid::CellCoord cell,const battle::Dugout& d,bool open);
    void demolish(grid::CellCoord cell,const gen::Placement& p);
    void impact(const gen::Placement& p,grid::CellCoord cell,glm::dvec2 at,float radius,bool destructive,float core=0.f,std::optional<double> altitude={},Payload payload=Payload::Standard);
    bool scorch(grid::CellCoord cell,const Scorch& mark,bool destructive,std::vector<Tree>* affected=nullptr);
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
    struct Grove { std::vector<Trunk> roots; bool loaded=true; Neighbours neighbours{}; };
    std::uint64_t revision_=0;
    double now_=0.;
    std::unordered_map<std::uint64_t,Grove> groves_;
    std::unordered_map<std::uint64_t,Cell> changes_;
    struct Falling {
        grid::CellCoord cell;
        std::uint64_t seed;
        std::size_t index;
        double lands,failedAt;
        glm::dvec3 impact{},centre{};
        float wall=0,deck=0,radius=0;
        int floors=1;
    };
    std::vector<Falling> falling_;
    void drop(const Building& b,Structure& s,std::size_t index,double when);
    void land(glm::dvec3 focus,fx::Particles* particles);
    std::vector<Building> buildings_;
    std::vector<glm::dvec3> bottleBlasts_;
    std::vector<Ember> embers_;
    std::unordered_set<std::uint64_t> litTrees_;
    std::vector<std::uint64_t> dirty_;
    Cell& edit(grid::CellCoord cell);
    void publish(const Building& fire);
    void strike(const gen::Placement&,grid::CellCoord,glm::dvec3,bool explosive,float reach,Payload,bool exterior,bool roof=false);
    void erode(const Building& fire,double dt,fx::Particles* particles);
    void kindle(const Ember& ignition);
    void spread(const Ember& e,Transfer pass,const terrain::Island* ground);
};

}

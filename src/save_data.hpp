#pragma once

#include "campaign_state.hpp"
#include "fire.hpp"
#include "police/checkpoint.hpp"
#include <filesystem>
#include <optional>
#include <span>

namespace saves {

struct Clock {
    std::uint64_t steps{};
    double daylight{}, seconds{};
};

struct Windows {
    std::uint64_t seed{};
    std::vector<gen::BrokenPane> panes;
};

struct Panel {
    std::uint32_t index{};
    glm::vec3 rest{}, linear{}, angular{};
    glm::dvec3 at{};
    glm::vec4 rotation{};
    bool active{};
};

struct BurningPanel {
    grid::CellCoord cell{};
    std::uint32_t index{};
    glm::vec2 local{};
    glm::dvec3 at{};
    float age{}, duration{};
};

struct Cell {
    fire::Cell damage;
    std::vector<Windows> glass;
    std::vector<Panel> panels;
    bool modified=false; // A catch-up worker changed the contents of this cell.
};

struct Stand {
    grid::CellCoord cell{};
    std::vector<fire::Trunk> roots;
};
struct Region {
    double fireTime{};
    std::vector<fire::Building> fires;
    std::vector<fire::Ember> embers;
    std::vector<BurningPanel> burning;
    battle::CampaignState battles;
    std::vector<Stand> stands;
    double fireSavedAt=0.;
    bool summer=true;

    bool burningNow() const { return !embers.empty() || !fires.empty() || !burning.empty(); }
};

struct Patch {
    unsigned id{};
    std::uint64_t fingerprint{};
    Region region;
    std::vector<Cell> cells;
    bool caughtUp=false;
};

struct Snapshot {
    Clock clock;
    std::vector<Patch> away;
    Region region;
    std::vector<Cell> cells;
    bool hasCampaign=true;
    police::Checkpoint record{};
};

struct Location {
    std::filesystem::path file;
    std::uint64_t seed{}, fingerprint{};
    unsigned region{};
    std::optional<std::uint64_t> window{};
};
Location location(const std::filesystem::path& directory,const town::Plan& plan);
using Bytes=std::vector<std::uint8_t>;
Bytes encode(const Cell& cell);
Bytes encode(const Region& state);
Bytes encode(const police::History& state);
Bytes encode(const police::Checkpoint& state);
bool decode(std::span<const std::uint8_t> data,police::Checkpoint& state);
bool decode(std::span<const std::uint8_t> data,police::History& state);
bool decode(std::span<const std::uint8_t> data,Cell& cell);
bool decode(std::span<const std::uint8_t> data,Region& state);
enum class Result { Empty, GlobalClock, Loaded, Error };
enum class Read { World, CampaignOnly };
class DamageIndex;
Result read(const Location& location,Snapshot& state,Read scope=Read::World,DamageIndex* index=nullptr);
std::optional<std::vector<Cell>> fetch(const Location& location,std::span<const grid::CellCoord> cells);
std::vector<Patch> otherFires(const Location& location);
bool write(const Location& location,const Snapshot& state,bool replace);

}

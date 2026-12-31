#pragma once

#include "fire_history.hpp"
#include "damage_index.hpp"

#include <future>
#include <optional>

class Play;
namespace battle { class Campaign; }

// One owner per live region. No gameplay or physics object is touched
// by the database writer. The game constructs the reader on its boot worker.
class WorldSave {
public:
    WorldSave(const std::filesystem::path& directory,const town::Plan& plan,Play& play,battle::Campaign& campaign,
              saves::Read scope=saves::Read::World,std::optional<glm::dvec2> focus={},
              saves::DamageBudget budget={});
    ~WorldSave();
    static bool advancing();
    std::optional<double> daylight() const { return daylight_; }
    bool loaded() const { return loaded_; }
    void tick(double dt,double sun,bool travelling=false);
    void visit(glm::dvec2 at);
    enum class Crossing { Ready, Waiting, Error };
    Crossing prepareCrossing();
    bool flush();
    void handoff(WorldSave& departing);
    static void transferDamage(Play& from,Play& to);

private:
    bool restore(const town::Plan& plan,saves::Snapshot& snapshot);
    saves::Snapshot capture();
    bool finish();
    void autosave();
    static bool valid(const town::Plan& plan,std::span<const saves::Cell> cells);
    void install(std::span<saves::Cell> cells);
    void maintain(glm::dvec2 at);
    void prune(glm::dvec2 at);
    void accept(std::optional<std::vector<saves::Cell>> cells);
    Play& play_;
    battle::Campaign& campaign_;
    saves::Location location_;
    fire::History history_;
    saves::DamageIndex index_;
    std::future<std::optional<std::vector<saves::Cell>>> incoming_;
    double nextPrune_=0.;
    bool started_=false,recovered_=false;
    std::future<std::vector<saves::Patch>> neighbours_;
    std::optional<double> daylight_;
    bool loaded_=false, enabled_=true, pending_=false;
    double elapsed_=0.;
    std::future<bool> writer_;
    std::vector<std::uint64_t> inFlight_;
};

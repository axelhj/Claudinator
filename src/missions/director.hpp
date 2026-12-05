// The missions of one game (pure): the seed's missions, the progress file, and the run in play.
// Each crime series offers one mission at a time, its first open one (offered()). It says what
// to show: markers standing in the world (a glow over each offered start near the player, a
// ring at the next point of the active run) and compass blips (the active objective, or else
// each crime series' offered start). The last run's end stays as outcome()
// for the HUD. Fares come in order: while the player drives a taxi the next open one shows
// (a beacon and a blip at its start), and pulling up there starts it (kFareReach).
#pragma once

#include "missions/mission.hpp"
#include "missions/progress.hpp"
#include "plan.hpp"

#include <glm/glm.hpp>

#include <filesystem>
#include <optional>
#include <vector>

namespace missions {

struct Marker {
    glm::dvec3 pos{0.0};  // world, on the road or sidewalk
    glm::vec3 colour{1.0f};
    bool ring = false;  // a checkpoint ring (kReach across); else a start's beacon
};

struct Blip {
    glm::dvec2 at{0.0};  // world xz
    glm::vec3 colour{1.0f};
    bool objective = false;  // the active run's next point (the edge arrow points to it)
    bool airbase = false;
};

// How the last run ended.
struct Outcome {
    int id = -1;  // -1: no run has ended yet
    State state = State::Waiting;
    Fail fail = Fail::None;
    float age = 0.0f;  // s since
};

class Director {
public:
    static constexpr double kBeaconRange = 800.0;  // m: start markers nearer than this stand
    static constexpr double kFareReach = 10.0;     // m from a fare's start to pull up

    Director(const town::Plan& plan, std::filesystem::path progressFile);

    // Starts mission `id` at once (its giver's part comes later); false if passed or unknown.
    bool start(int id);
    void update(const Status& s, float dt);
    void quit() { fail(Fail::Quit); }  // gives up the active run (it fails)
    void fail(Fail f);                 // the active run fails (f)
    const Outcome& outcome() const { return outcome_; }
    float trophyAge() const { return trophyAge_; }  // s since the trophy was won here; -1 if not

    // taxi: the player drives a taxi (the next fare shows).
    std::vector<Marker> markers(glm::dvec2 player, bool taxi = false) const;
    std::vector<Blip> blips(glm::dvec2 player, bool taxi = false) const;
    int nextFare() const;  // the first open fare; -1 when all are done
    // The series' mission on offer: its first open one (a fare: the next fare); -1 if none.
    int offer(Series s) const;
    bool offered(const Mission& m) const { return offer(m.series) == m.id; }

    const std::vector<Mission>& missions() const { return missions_; }
    const Run* run() const { return run_ ? &*run_ : nullptr; }
    const Progress& progress() const { return progress_; }
    float percent() const { return progress_.percent(seed_); }

private:
    bool open(const Mission& m) const { return !progress_.passed(seed_, m.id); }
    glm::dvec3 ground(glm::dvec2 p) const;
    void finish();  // records a run that has ended and drops it

    const town::Plan& plan_;
    std::uint64_t seed_;
    std::vector<Mission> missions_;
    Progress progress_;
    std::optional<Run> run_;
    Outcome outcome_;
    float trophyAge_ = -1.0f;
};

}  // namespace missions

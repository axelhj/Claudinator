                                                                                                
                                                                                               
                                                                                            
                                                                                             
                                                                           
                                                                                           
                                                                                   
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
    glm::dvec3 pos{0.0};                                   
    glm::vec3 colour{1.0f};
    bool ring = false;                                                             
};

struct Blip {
    glm::dvec2 at{0.0};             
    glm::vec3 colour{1.0f};
    bool objective = false;                                                              
    bool airbase = false;
    double elevation = 0.0;
};

                          
struct Outcome {
    int id = -1;                             
    State state = State::Waiting;
    Fail fail = Fail::None;
    float age = 0.0f;            
};

class Director {
public:
    static constexpr double kBeaconRange = 800.0;                                            
    static constexpr double kFareReach = 10.0;                                        

    Director(const town::Plan& plan, std::filesystem::path progressFile,
             const std::filesystem::path& legacy = {});

                                                                                              
    bool start(int id, Seat vehicle);
    void update(const Status& s, float dt);
    void quit() { fail(Fail::Quit); }                                       
    void fail(Fail f);                                            
    const Outcome& outcome() const { return outcome_; }
    float trophyAge() const { return trophyAge_; }                                               

                                                            
    std::vector<Marker> markers(glm::dvec2 player, bool seated = false) const;
    std::vector<Blip> blips(glm::dvec2 player, bool seated = false) const;
    double offerHeight(glm::dvec2 p) const { return ground(p,true).y; }
    int nextFare() const;                                              
                                                                                            
    int offer(Series s) const;
    bool offered(const Mission& m) const { return offer(m.series) == m.id; }

    const std::vector<Mission>& missions() const { return missions_; }
    const Run* run() const { return run_ ? &*run_ : nullptr; }
    const Progress& progress() const { return progress_; }
    void inheritProgress(const Director& from) { progress_.inherit(seed_, from.progress_); }
    float percent() const { return progress_.percent(seed_); }

private:
    bool open(const Mission& m) const { return !progress_.passed(seed_, m.id); }
    glm::dvec3 ground(glm::dvec2 p, bool sidewalk) const;
    void finish();                                              

    const town::Plan& plan_;
    std::uint64_t seed_;
    std::vector<Mission> missions_;
    mutable std::vector<glm::dvec3> street_, kerb_;
    Progress progress_;
    std::optional<Run> run_;
    Outcome outcome_;
    float trophyAge_ = -1.0f;
};

}                       

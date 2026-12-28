#pragma once

#include <glm/glm.hpp>

#include <array>
#include <memory>
#include <vector>

namespace battle {

// Positions stay in Battle's map coordinates up to the world projection.
// A passenger travels inside a vehicle and gets no separate walking body.
enum class Kind { Infantry, Ops, Operator, Pilot, Crew, Tank, Truck, Gun, AA, Quad, Wing, Jet };

struct Unit {
    Kind kind;
    int side, group, id;
    glm::dvec2 from, to;
    double heading;
    bool flying;
};
struct Event {
    glm::dvec2 from, at;
    int side;
    bool heavy, bomb, direct;
};

class Host {
public:
    Host();
    ~Host();
    Host(const Host&)=delete;
    Host& operator=(const Host&)=delete;
    // The returned events belong only to turns settled in this call.
    void advance(double seconds);
    const auto& units() const { return units_; }
    const auto& bases() const { return bases_; }
    const auto& events() const { return events_; }
    const auto& incoming() const { return incoming_; }
    double untilImpact() const { return duration_-elapsed_; }
    double fraction() const { return ended_ ? 1. : elapsed_/duration_; }
    bool ended() const { return ended_; }
    int turn() const { return turn_; }
private:
    struct State;
    std::unique_ptr<State> state_;
    std::array<glm::dvec2,2> bases_{};
    std::vector<Unit> units_;
    std::vector<Event> events_, incoming_;
    int turn_=0;
    double duration_=0, elapsed_=0;
    bool ended_=false;
    void readTurn();
};
}

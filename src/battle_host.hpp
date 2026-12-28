#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace battle {

// Positions stay in Battle's map coordinates up to the world projection.
// Each scenario has a distinct seed. IDs are stable across turn snapshots.
using Key=std::uint32_t;
constexpr Key key(int seed,int side,int group,int id=0) {
    return (Key(seed)<<16)|(Key(side)<<12)|(Key(group)<<6)|Key(id);
}
constexpr int sideOf(Key k) { return (k>>12)&3; }
constexpr int groupOf(Key k) { return (k>>6)&63; }
constexpr int personOf(Key k) { return k&63; }
constexpr Key seat(int id) { return Key(1)<<(id-1); }
enum class Kind { Infantry, Ops, Operator, Pilot, Crew, Tank, Truck, Gun, AA, Quad, Wing, Jet };

// One-based index into Battle's append-only works table. The owner
// and built parts remain valid after the squad has moved on.
struct Work {
    int id,side,group;
    glm::dvec2 at;
    bool complete,ditch,wall,bags,plate,shelter;
};

struct Unit {
    Kind kind;
    int side, group, id;
    glm::dvec2 from, to;
    double heading;
    bool flying;
    Key crew=0;
    bool dug=false, hidden=false;
    int work=0;
    bool sheltered=false;
    Key identity(int seed) const { return key(seed,side,group,id); }
};
enum class Posture { Standing, Crouching, Seated, Fallen, Climbing };
struct Person {
    Kind kind;
    glm::dvec3 at;
    float heading;
    int side;
    float phase;
    bool moving;
    Key key=0;
    Posture posture=Posture::Standing;
    glm::vec3 up{0,1,0};
    std::optional<float> aim{};
    std::uint32_t ladder=0; // Held through the approach and both landings.
};

struct Event {
    glm::dvec2 from, at;
    int side;
    bool heavy, bomb, direct;
};

// A turn can be displayed while Lua resolves the following one. No Lua
// state or mutable gameplay objects cross the worker boundary.
class Turn {
public:
    const auto& works() const { return works_; }
    const auto& units() const { return units_; }
    const auto& bases() const { return bases_; }
    const auto& events() const { return events_; }
    const auto& incoming() const { return incoming_; }
    double untilImpact() const { return duration_-elapsed_; }
    double fraction() const { return ended_ ? 1. : elapsed_/duration_; }
    bool ended() const { return ended_; }
    void retire(Key who);
    int turn() const { return turn_; }
    void interpolate(double dt) { elapsed_+=std::min(dt,untilImpact()); }
protected:
    std::array<glm::dvec2,2> bases_{};
    std::vector<Work> works_;
    std::vector<Unit> units_;
    std::vector<Event> events_, incoming_;
    int turn_=0;
    double duration_=0, elapsed_=0;
    bool ended_=false;
};

class Host : public Turn {
public:
    explicit Host(int seed=9,int warmup=485);
    ~Host();
    Host(const Host&)=delete;
    Host& operator=(const Host&)=delete;
    // The returned events belong only to turns settled in this call.
    void advance(double seconds);
    void remove(Key who);
private:
    struct State;
    std::unique_ptr<State> state_;
    void readTurn();
};
}

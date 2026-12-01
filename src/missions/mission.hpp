// Missions (pure, no GL): 5 colour series of 15. Four are crime runs (checkpoints in order,
// or a delivery: a pick-up, then a drop-off), the fifth taxi fares (a delivery in a taxi).
// A Run is one mission in play: waiting at its giver, then active till it is passed or failed.
// The game tells it each frame where the player is and what has happened to them (Status).
#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <optional>
#include <vector>

namespace missions {

inline constexpr int kSeries = 5, kPerSeries = 15, kMissions = kSeries * kPerSeries;
enum class Series : std::uint8_t { Red, Green, Blue, Purple, Taxi };
glm::vec3 seriesColour(Series s);

enum class Kind : std::uint8_t { Checkpoints, Delivery, Fare };
// KeepCar: the package is loaded into the car driven at the pick-up, which must reach the
// drop-off unwrecked; Chaser: a car hunts the player.
enum class Condition : std::uint8_t { None, KeepCar, Chaser };

struct Mission {
    int id = 0;  // series * kPerSeries + index, stable per seed
    Series series = Series::Red;
    Kind kind = Kind::Checkpoints;
    Condition condition = Condition::None;
    glm::dvec2 start{0.0};           // where the giver (or a fare) waits
    glm::dvec2 facing{0.0, 1.0};     // from the start towards the carriageway (unit)
    std::vector<glm::dvec2> points;  // checkpoints in order; deliveries and fares: pick-up, drop-off
    float time = 0.0f;               // seconds to finish once accepted; 0 = no timer
};

inline constexpr float kReach = 6.0f;      // m from a point counts as there
inline constexpr float kOutOfTaxi = 5.0f;  // s a fare waits while the driver is out

enum class State : std::uint8_t { Waiting, Active, Passed, Failed };
enum class Fail : std::uint8_t { None, Time, Wrecked, Caught, LeftTaxi, Quit, BlewUp, Died };

// What the game tells a run each frame.
struct Status {
    glm::dvec2 at{0.0};        // the player, or the car they drive
    bool wrecked = false;      // the car kept since the pick-up is wrecked
    bool caught = false;       // the chaser has the player
    bool taxi = false;         // driving a taxi
    bool driving = false;      // in a car (a kept-car delivery: the one kept since the pick-up)
};

class Run {
public:
    explicit Run(const Mission& m) : m_(m) {}

    void accept();  // Waiting -> Active
    void quit() { fail(Fail::Quit); }  // Active -> Failed
    void fail(Fail f);                 // Active -> Failed (f)
    void update(const Status& s, float dt);

    const Mission& mission() const { return m_; }
    State state() const { return state_; }
    Fail fail() const { return fail_; }
    int next() const { return next_; }  // the next point's index
    // Reached the pick-up of a delivery or fare (the package or passenger is aboard).
    bool carrying() const { return m_.kind != Kind::Checkpoints && next_ > 0; }
    float timeLeft() const { return left_; }  // seconds; 0 without a timer
    // Where to go next while active.
    std::optional<glm::dvec2> target() const;

private:
    void failWith(Fail f);

    Mission m_;
    State state_ = State::Waiting;
    Fail fail_ = Fail::None;
    int next_ = 0;
    float left_ = 0.0f, outOfTaxi_ = 0.0f;
};

}  // namespace missions

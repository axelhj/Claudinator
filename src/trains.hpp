// The railway's trains (pure; railway.hpp): high-speed sets of gen::kTrainCars cars running
// both ways round the loop on the right-hand track, about every kHeadway seconds each way.
// - One timetable per direction: the speed at each point of the line the most it can be
//   under kTop, the curves (kLateral m/s² sideways) and stopping at each station (its middle
//   at the platforms' middle) with kAccel and kBrake; kDwell seconds at each. A train's place
//   is a pure function of the time, so they never meet and need no simulation.
// - Each car rides on two bogies on its track (kBogie from its middle), so it follows curves
//   and grades; the cars draw as one skinned mesh (TrainDraw).
// - Play asks for a stopped train's door near the player (boarding), and whether a moving car
//   is where the player is (knocked over).
#pragma once

#include "railway.hpp"
#include "vehicle_draw.hpp"

#include <glm/glm.hpp>

#include <optional>
#include <utility>
#include <vector>

class Trains {
public:
    static constexpr double kTop = 83.0;      // m/s (300 km/h)
    static constexpr double kAccel = 0.5, kBrake = 0.7, kLateral = 0.9;  // m/s²
    static constexpr double kDwell = 15.0, kHeadway = 60.0;              // s
    static constexpr double kLength = gen::kTrainCars * (gen::kCarLength + gen::kCarGap) - gen::kCarGap;
    static constexpr float kRailTop = 0.16f;  // m over the sleepers' top

    struct Train {
        int dir = 1;          // +1 along the line's arc, -1 against it
        double head = 0.0;    // the nose's arc
        double speed = 0.0;   // m/s
        int stopped = -1;     // the station it stands at, or -1
    };
    struct Pose {
        glm::dvec3 pos{0.0};      // the rail top under the car's middle
        glm::mat3 rot{1.0f};      // model -> world (x left, y up, z forward)
    };

    explicit Trains(const town::Railway& rail);
    void update(double time);  // every train's place at that time (s)
    const std::vector<Train>& trains() const { return trains_; }
    int perDirection(int dir) const { return count_[dir > 0 ? 0 : 1]; }
    double period(int dir) const { return table_[dir > 0 ? 0 : 1].period; }
    Pose car(const Train& t, int c) const;  // c = 0: the leading car
    void draws(glm::dvec3 near, double reach, std::vector<TrainDraw>& out) const;
    // A stopped train's door (on its platform side) within `reach` of the feet: the train's
    // index and the door's foot (on the platform).
    std::optional<std::pair<int, glm::vec3>> doorNear(glm::vec3 feet, float reach) const;
    glm::vec3 door(int train) const;  // the leading car's front door on its platform side
    // The velocity of a moving car p is in (its box grown by margin), if any.
    std::optional<glm::vec3> hit(glm::vec3 p, float margin) const;

private:
    struct Timetable {
        std::vector<std::size_t> point;  // order k -> the line's point (k = n: back at the first)
        std::vector<double> v, arrive, leave;
        std::vector<int> station;        // order k -> the station it stops at there, or -1
        double period = 0.0;
    };
    void build(int dir);
    double arcOf(const Timetable& tt, int dir, double tau, double& speed, int& stopped) const;
    glm::dvec3 trackAt(double s, int dir) const;

    const town::Railway& rail_;
    Timetable table_[2];
    int count_[2] = {0, 0};
    std::vector<Train> trains_;
};

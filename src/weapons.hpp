                                               
#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

class Rng;
namespace town { class Plan; }

namespace weapons {

enum class Id : std::uint8_t { Knife, Pistol, HeavyPistol, Compact, Machine, Pump, Auto, Rocket, Flame, Rotary, Hands, Flare, Count };
inline constexpr int kCount = int(Id::Count);
inline constexpr int kNormalAmmo = 600, kMilitaryAmmo = 3000, kFlares = 24;

struct Spec {
    const char* name;
    int group;
    int pickupAmmo;
    float interval, spread, recoil, range, oomph;
    int rays;
    bool repeat, heavy;
    float soundPitch;
    int joules = 0; // Per ray, including individual shotgun pellets.
    bool melee() const { return pickupAmmo == 0; }
};

const Spec& spec(Id id);
glm::vec3 spreadRay(glm::vec3 direction, float spread, Rng& random);
const char* category(int group);

class Inventory {
public:
    Id selected() const { return selected_; }
    int ammo(Id id) const { return ammo_[int(id)]; }
    bool owns(Id id) const { return ammo(id) >= 0; }
    float panel() const { return panel_; }
    int unavailable() const { return unavailable_; }
    bool carriesBag() const { return ammo(Id::Rocket) > 0 || ammo(Id::Flame) > 0 || ammo(Id::Rotary) > 0; }
    float punch() const;
    float kick() const { return kick_; }
    float slash() const { return slash_; }
    float spin() const { return spin_; }
    bool select(int group);
    bool cycle(int direction);
    void receive(Id id);
    bool purchase(Id id);
    void update(float dt, bool held);
    bool fire(bool held);
private:
    bool choose(Id id);
    std::array<int, kCount> ammo_{0, kNormalAmmo, -1, -1, -1, -1, -1, -1, -1, -1, 0, kFlares};
    int unavailable_ = 0;
    Id selected_ = Id::Pistol;
    float panel_ = 0.0f, cooldown_ = 0.0f, kick_ = 0.0f, slash_ = 1.0f, spin_ = 0.0f;
};

struct Fired { Id id; glm::vec3 at, dir; };
enum class Visual : std::uint8_t { Item, MilitaryBag, Tracer, Missile, Incendiary, Bomb,
                                   Canopy, Harness, Riser, Line, Toggle };
struct Draw {
    Id id;
    glm::dvec3 at;
    glm::mat4 pose;
    float barrel = 0.0f;
    Visual visual = Visual::Item;
};
struct Pickup { Id id; glm::dvec3 at; bool taken = false; std::optional<float> tableYaw; };
struct Table {
    glm::dvec3 base;
    float yaw;
};
inline constexpr float kTableTop = 0.90f;
struct TablePart { glm::vec3 centre, half; };
inline constexpr std::array<TablePart, 5> kTableParts{{
    {{0, kTableTop - .055f, 0}, {1.65f, .055f, .58f}},
    {{-1.42f, .395f, -.43f}, {.055f, .395f, .055f}},
    {{-1.42f, .395f, .43f}, {.055f, .395f, .055f}},
    {{1.42f, .395f, -.43f}, {.055f, .395f, .055f}},
    {{1.42f, .395f, .43f}, {.055f, .395f, .055f}},
}};
struct Starter {
    glm::dvec2 spawn;
    float yaw;
    std::array<Table, 2> tables;
};
struct Supply {
    std::vector<Pickup> pickups;
    std::vector<Table> tables;
};
std::optional<Starter> starter(const town::Plan& plan);
void addStarterPickups(std::vector<Pickup>& out, const Starter& site);
Supply supplies(const town::Plan& plan);

}                      

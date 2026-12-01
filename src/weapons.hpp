// Inventory and tuning for the game's weapons.
#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace town { class Plan; }

namespace weapons {

enum class Id : std::uint8_t { Knife, Pistol, HeavyPistol, Compact, Machine, Pump, Auto, Rocket, Flame, Rotary, Count };
inline constexpr int kCount = int(Id::Count);

struct Spec {
    const char* name;
    int group;
    int pickupAmmo;
    float interval, spread, recoil, range, oomph;
    int rays;
    bool repeat, heavy;
    float soundPitch;
};

const Spec& spec(Id id);
const char* category(int group);

class Inventory {
public:
    Id selected() const { return selected_; }
    int ammo(Id id) const { return ammo_[int(id)]; }
    bool owns(Id id) const { return ammo(id) >= 0; }
    float panel() const { return panel_; }
    float kick() const { return kick_; }
    float slash() const { return slash_; }
    float spin() const { return spin_; }
    bool select(int group);
    bool cycle(int direction);
    void receive(Id id);
    void update(float dt, bool held);
    bool fire(bool held);
private:
    bool choose(Id id);
    std::array<int, kCount> ammo_{0, 60, -1, -1, -1, -1, -1, -1, -1, -1};
    Id selected_ = Id::Pistol;
    float panel_ = 0.0f, cooldown_ = 0.0f, kick_ = 0.0f, slash_ = 1.0f, spin_ = 0.0f;
};

struct Fired { Id id; glm::vec3 at, dir; };
struct Draw { Id id; glm::dvec3 at; glm::mat4 pose; float barrel = 0.0f; };
struct Pickup { Id id; glm::dvec3 at; bool taken = false; };
std::vector<Pickup> pickups(const town::Plan& plan);

}  // namespace weapons

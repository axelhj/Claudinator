#include "weapons.hpp"

#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace weapons {
namespace {

constexpr std::array<Spec, kCount> kSpecs{{
    // name, group, pickup ammo, interval, spread, kick, reach, impulse, rays, repeat, heavy, pitch
    {"Knife",           1,   0, .48f, .00f, .02f,   1.8f,  .8f, 1, false, false, 1.5f},
    {"Pistol",          2,  45, .26f, .01f, .07f, 150.0f, 1.0f, 1, false, false, 1.0f},
    {"Heavy pistol",    2,  32, .36f, .02f, .13f, 140.0f, 1.4f, 1, false, false,  .8f},
    {"Compact SMG",     3,  90, .10f, .04f, .05f,  90.0f,  .8f, 1, true,  false, 1.2f},
    {"Machine gun",     3, 100, .13f, .03f, .08f, 160.0f, 1.1f, 1, true,  true,   .9f},
    {"Pump shotgun",    4,  24, .82f, .10f, .19f,  48.0f,  .6f, 7, false, true,   .7f},
    {"Auto shotgun",    4,  30, .30f, .12f, .12f,  42.0f,  .5f, 6, true,  true,   .76f},
    {"Rocket launcher", 5,   8, .96f, .02f, .14f, 180.0f, 1.0f, 1, false, true,   .6f},
    {"Flamethrower",    5, 120, .08f, .10f, .02f,  10.0f,  .0f, 3, true,  true,   .5f},
    {"Minigun",         5, 180, .06f, .07f, .06f, 130.0f, 1.0f, 1, true,  true,  1.1f},
}};

}  // namespace

const Spec& spec(Id id) { return kSpecs[std::size_t(id)]; }

const char* category(int group) {
    constexpr std::array names{"Melee", "Light", "Automatic", "Shotguns", "Special"};
    return names[std::size_t(group - 1)];
}

bool Inventory::choose(Id id) {
    if (!owns(id)) return false;
    if (selected_ != id) spin_ = 0.0f, kick_ = 0.0f, slash_ = 1.0f;
    selected_ = id;
    panel_ = 2.0f;
    return true;
}

bool Inventory::select(int group) {
    const int first = spec(selected_).group == group ? int(selected_) + 1 : 0;
    for (int n = 0; n < kCount; ++n) {
        const Id id = Id((first + n) % kCount);
        if (spec(id).group == group && choose(id)) return true;
    }
    return false;
}

bool Inventory::cycle(int direction) {
    if (direction == 0) return false;
    for (int n = 1; n <= kCount; ++n) {
        const int offset = direction > 0 ? n : -n;
        if (choose(Id((int(selected_) + kCount + offset) % kCount))) return true;
    }
    return false;
}

void Inventory::receive(Id id) {
    const bool newItem = !owns(id);
    int& count = ammo_[int(id)];
    count = std::min(std::max(count, 0) + spec(id).pickupAmmo, 999);
    if (newItem) choose(id);
    panel_ = 2.0f;
}

void Inventory::update(float dt, bool held) {
    panel_ = std::max(0.0f, panel_ - dt);
    cooldown_ -= dt;
    kick_ *= std::exp(-15.0f * dt);
    slash_ = std::min(1.0f, slash_ + dt / spec(Id::Knife).interval);
    const bool winding = selected_ == Id::Rotary && held && ammo(selected_) > 0;
    spin_ = winding ? std::min(1.0f, spin_ + dt / .46f) : std::max(0.0f, spin_ - dt / .34f);
}

bool Inventory::fire(bool held) {
    const Spec& s = spec(selected_);
    if (held && !s.repeat) return false;
    panel_ = 2.0f;
    if (cooldown_ > 0.0f || (selected_ == Id::Rotary && spin_ < 1.0f)) return false;
    if (selected_ == Id::Knife) slash_ = 0.0f;
    else if (ammo(selected_) > 0) --ammo_[int(selected_)];
    else return false;
    cooldown_ = s.interval + (held ? std::max(cooldown_, -.04f) : 0.0f);
    kick_ = s.recoil;
    return true;
}

std::vector<Pickup> pickups(const town::Plan& plan) {
    std::vector<Pickup> out;
    const auto place = [&](Id id, glm::dvec2 at, float lift) {
        out.push_back({id, {at.x, plan.island().ground(at) + lift, at.y}});
    };
    const glm::dvec2 centre = plan.island().centre();
    for (int i = int(Id::HeavyPistol); i <= int(Id::Auto); ++i) {
        const double a = .55 * double(i);
        place(Id(i), centre + 18.0 * glm::dvec2(std::cos(a), std::sin(a)), .38f);
    }
    for (const town::Plot& p : plan.plots()) {
        if (!p.square) continue;
        const auto key = rng::hash(plan.seed(), p.seed, 0xA230);
        place(Id(int(Id::Pistol) + key % 6), p.centre + p.front * (0.25 * p.size.y), .48f);
    }
    for (const town::Airfield& a : plan.airfields()) {
        if (!a.military) continue;
        for (int i = int(Id::Rocket); i <= int(Id::Rotary); ++i)
            place(Id(i), a.at(town::kGateU - 22.0 + 5.0 * (i - int(Id::Rocket)), a.apronTo() - 13.0), .4f);
    }
    return out;
}

}  // namespace weapons

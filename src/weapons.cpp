#include "weapons.hpp"

#include "gen/airfield.hpp"
#include "gen/road_mesh.hpp"
#include "plan.hpp"
#include "province_survey.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace weapons {
namespace {

constexpr std::array<Spec, kCount> kSpecs{{
                                                                                                   
    {"Knife",           1,   0, .48f, .00f, .02f,   1.8f,  .8f, 1, false, false, 1.5f},
    {"Pistol",          2, kNormalAmmo,   .26f, .002f, .07f, 150.0f, 1.0f, 1, false, false, 1.0f, 500},
    {"Heavy pistol",    2, kNormalAmmo,   .36f, .003f, .13f, 140.0f, 1.4f, 1, false, false,  .8f, 1000},
    {"Compact SMG",     3, kNormalAmmo,   .10f, .04f, .05f,  90.0f,  .8f, 1, true,  false, 1.2f, 500},
    {"Machine gun",     3, kNormalAmmo,   .13f, .03f, .08f, 160.0f, 1.1f, 1, true,  true,   .9f, 2500},
    {"Pump shotgun",    3, kNormalAmmo,   .82f, .10f, .19f,  48.0f,  .6f, 7, false, true,   .7f, 450},
    {"Auto shotgun",    3, kNormalAmmo,   .30f, .12f, .12f,  42.0f,  .5f, 6, true,  true,   .76f, 400},
    {"Rocket launcher", 4, kMilitaryAmmo, .96f, .02f, .14f, 180.0f, 1.0f, 1, false, true,   .6f},
    {"Flamethrower",    4, kMilitaryAmmo, .08f, .07f, .02f,  18.0f,  .0f, 3, true,  true,   .5f},
    {"Minigun",         4, kMilitaryAmmo, .06f, .07f, .06f, 130.0f, 1.0f, 1, true,  true,  1.1f, 3500},
    {"Bare hands",      1,   0, .38f, .00f, .00f,   1.0f, .42f, 1, false, false, 1.0f},
}};

void addTablePickups(std::vector<Pickup>& out, const Table& table, int first, int end) {
    const glm::dvec3 right(std::cos(table.yaw), 0.0, -std::sin(table.yaw));
    for (int i = first; i < end; ++i) {
        const double x = (double(i - first) - (end - first - 1) * 0.5) * 0.82;
        const Id id = Id(i);
        const float thickness = id == Id::Knife ? .018f : id == Id::Rotary ? .13f :
            id == Id::Flame ? .095f : id == Id::Rocket ? .08f : spec(id).heavy ? .051f : .024f;
        const float angle = id == Id::Rotary || id == Id::Flame ? .95f : .55f;
        out.push_back({id, table.base + right * x + glm::dvec3(0, kTableTop + thickness, 0), false, table.yaw + angle});
    }
}

}              

glm::vec3 spreadRay(glm::vec3 direction, float spread, Rng& random) {
    const glm::vec3 axis = std::abs(direction.y) < .99f ? glm::vec3(0,1,0) : glm::vec3(1,0,0);
    const auto right = glm::normalize(glm::cross(direction, axis));
    const auto up = glm::cross(right, direction);
    const float x = random.uniform(-1,1), y = random.uniform(-1,1);
    return glm::normalize(direction + spread * (right * x + up * y));
}

const Spec& spec(Id id) { return kSpecs[std::size_t(id)]; }

const char* category(int group) {
    constexpr std::array names{"1  Melee", "2  Handguns", "3  Auto / heavy", "4  Military"};
    return names[std::size_t(group - 1)];
}

bool Inventory::choose(Id id) {
    if (!owns(id)) return false;
    if (selected_ != id) spin_ = 0.0f, kick_ = 0.0f, slash_ = 1.0f;
    selected_ = id;
    unavailable_ = 0;
    panel_ = 2.0f;
    return true;
}

bool Inventory::select(int group) {
    if (group < 1 || group > 4) return false;
    const int first = spec(selected_).group == group ? int(selected_) + 1 : 0;
    for (int n = 0; n < kCount; ++n) {
        const Id id = Id((first + n) % kCount);
        if (spec(id).group == group && choose(id)) return true;
    }
    unavailable_ = group;
    panel_ = 2.0f;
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
    ammo_[int(id)] = spec(id).pickupAmmo;
    if (newItem) choose(id);
    unavailable_ = 0;
    panel_ = 2.0f;
}

bool Inventory::purchase(Id id) {
    // An ordinary pickup keeps the current weapon on a refill. A counter
    // selection always equips the chosen item, even if it is already owned.
    if (id<Id::Pistol || id>Id::Rotary) return false;
    receive(id);
    return choose(id);
}

void Inventory::update(float dt, bool held) {
    panel_ = std::max(0.0f, panel_ - dt);
    cooldown_ -= dt;
    kick_ *= std::exp(-15.0f * dt);
    if (slash_ < 1.0f) slash_ = std::min(1.0f, slash_ + dt / spec(selected_).interval);
    const bool winding = selected_ == Id::Rotary && held && ammo(selected_) > 0;
    spin_ = winding ? std::min(1.0f, spin_ + dt / .46f) : std::max(0.0f, spin_ - dt / .34f);
}

float Inventory::punch() const {
    if (selected_ != Id::Hands || slash_ >= 1.0f) return 0.0f;
    // Reach full extension a third of the way through the strike and ease back.
    const float t = std::min(3.0f * slash_, 1.5f * (1.0f - slash_));
    return t * t * (3.0f - 2.0f * t);
}

bool Inventory::fire(bool held) {
    const Spec& s = spec(selected_);
    if (held && !s.repeat) return false;
    unavailable_ = 0;
    panel_ = 2.0f;
    if (cooldown_ > 0.0f || (selected_ == Id::Rotary && spin_ < 1.0f)) return false;
    if (s.melee()) slash_ = 0.0f;
    else if (ammo(selected_) > 0) --ammo_[int(selected_)];
    else return false;
    cooldown_ = s.interval + (held ? std::max(cooldown_, -.04f) : 0.0f);
    kick_ = s.recoil;
    return true;
}

Supply supplies(const town::Plan& plan) {
    Supply out;
    const auto place = [&](Id id, glm::dvec2 at, float lift) {
        out.pickups.push_back({id, {at.x, plan.island().ground(at) + lift, at.y}, false, std::nullopt});
    };
    const auto square=plan.island().planetary() ? starter(plan) : std::nullopt;
    const auto centre=square ? square->spawn : plan.startCentre();
    if (!plan.frame().streaming || square) for (int i = int(Id::HeavyPistol); i <= int(Id::Auto); ++i) {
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
        const glm::dvec2 at = a.at(town::kGateU - 17.0, a.apronTo() - 13.0);
        const float yaw = float(std::atan2(a.side.x, a.side.y));
        const Table table{{at.x, a.height + gen::kApronLift, at.y}, yaw};
        out.tables.push_back(table);
        addTablePickups(out.pickups, table, int(Id::Rocket), int(Id::Rotary) + 1);
    }
    return out;
}

std::optional<Starter> starter(const town::Plan& plan) {
    if (plan.showcase() != town::Showcase::None || (plan.frame().streaming &&
        (plan.towns().empty() || !town::province::hostsStarter(plan.frame(),plan.startCentre())))) return std::nullopt;
    const auto origin = plan.startCentre();
    const town::Plot* square = nullptr;
    for (const town::Plot& p : plan.plots())
        if (p.square && (!square || glm::length(p.centre - origin) <
                                   glm::length(square->centre - origin))) square = &p;
    const glm::dvec2 centre = square ? square->centre : origin;
    const glm::dvec2 front = square ? square->front : glm::dvec2(0, 1);
    const glm::dvec2 right(front.y, -front.x);
    Starter site{};
    site.spawn = centre + front * 4.0;
    site.yaw = float(std::atan2(-front.x, front.y));
    const float tableYaw = float(std::atan2(front.x, front.y));
    for (std::size_t i = 0; i < site.tables.size(); ++i) {
        const glm::dvec2 at = centre + right * ((double(i) - 0.5) * 4.1);
        const double floor = square ? gen::roadHeight(plan.island(), at) + gen::kKerbHeight + 0.01 :
                                      plan.island().ground(at);
        site.tables[i] = {{at.x, floor, at.y}, tableYaw};
    }
    return site;
}

void addStarterPickups(std::vector<Pickup>& out, const Starter& site) {
    addTablePickups(out, site.tables[0], int(Id::Knife), int(Id::Machine));
    addTablePickups(out, site.tables[1], int(Id::Machine), int(Id::Rocket));
}

}                      

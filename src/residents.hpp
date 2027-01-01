#pragma once

#include "anim/animator.hpp"
#include "gen/occupants.hpp"
#include "people.hpp"
#include "physics.hpp"

#include <optional>
#include <unordered_map>

namespace fx { struct Source; }
namespace fire { class Scene; }
namespace gen { struct Counter; }

namespace phys::tag {
inline constexpr std::uint64_t kResident=1ull<<53;
}

// Exactly one resident set follows the visible floor. A preview is visual
// only while the whole-building collider still seals the frontage.
class Residents {
public:
    Residents(phys::World& world,const People* people):world_(world),people_(people) {}
    ~Residents();
    Residents(const Residents&)=delete;
    Residents& operator=(const Residents&)=delete;

    void show(const gen::InteriorPlan& plan,int level,bool active);
    void show(const gen::Counter& counter);
    void clear();
    void update(float dt,glm::dvec3 player);
    void draws(std::vector<int>& variants,std::vector<glm::dvec3>& feet,std::vector<glm::mat4>& joints) const;
    int count() const { return int(people.size()); }
    int level() const { return level_; }
    bool active() const { return active_; }
    std::uint64_t witness(glm::dvec3 at,double range) const;

    struct Injury {
        std::uint64_t id;
        glm::dvec3 at;
        bool officer;
    };
    std::optional<Injury> hit(JPH::BodyID body,bool flame=false);
    std::vector<Injury> expose(const fire::Scene& scene);
    void fires(std::vector<fx::Source>& out) const;
    std::vector<Injury> blast(glm::dvec3 at,float radius);

private:
    struct Person {
        gen::Occupant plan;
        int variant;
        anim::Animator animator;
        glm::dvec3 feet{};
        glm::vec2 at{};
        float yaw{},speed{},gait{},time{},pause{},slump{};
        int next=1,direction=1;
        bool yielding=false;
        JPH::BodyID body{};
        bool sleeping=false;
        std::uint64_t witness() const { return plan.id | (1ull<<63); }
    };
    struct Sleep { glm::vec2 at; float yaw; double until,flames; };
    glm::dvec3 position(glm::vec2 local) const;
    float heading(glm::vec2 dir) const;
    bool prepare(std::uint64_t seed,int level,glm::dvec3 floor,glm::vec2 front,bool active,std::size_t breaches);
    void populate(std::vector<gen::Occupant> actors);
    void remove(Person& person);
    void add(Person& person);
    void move(Person& person,float dt,glm::dvec3 player);
    Injury sleep(Person& person,bool flame=false);

    phys::World& world_;
    const People* people_;
    std::vector<Person> people;
    std::unordered_map<std::uint64_t,Sleep> asleep;
    std::uint64_t seed_{};
    int level_=-1;
    std::size_t breaches_{};
    glm::dvec3 floor_{};
    glm::vec2 front_{};
    bool active_{};
    double time_{};
};

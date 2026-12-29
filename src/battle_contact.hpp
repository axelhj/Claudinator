#pragma once

#include "battle_host.hpp"
#include "military_draw.hpp"
#include "physics.hpp"
#include "weapons.hpp"

#include <unordered_map>

class Play;
namespace fx { struct Source; }
namespace phys { class Fences; }

namespace battle {

// The local physics world owns the contacts. The worker only ever
// receives stable scenario / side / unit / person identifiers.
class Contact {
public:
    explicit Contact(phys::World& world) : world_(world) {}
    ~Contact();
    Contact(const Contact&)=delete;
    Contact& operator=(const Contact&)=delete;

    void begin();
    void retire(int seed);
    void add(Person& soldier);
    bool isPerson(Key key) const;
    bool ladderBusy(std::uint32_t key) const;
    void add(MilitaryDraw& unit);
    void addJet(Key key,glm::dvec3 at,float heading);
    void lostJet(Key key);
    void heat(glm::dvec3 at,float reach);
    void fires(std::vector<fx::Source>& out) const;
    void finish(Play& play,float dt);
    void pushFences(phys::Fences& fences) const;
    void runOver(JPH::BodyID driver);
    void hit(Key key,const weapons::Spec& spec,bool flame);
    void blast(glm::dvec3 at,float radius,float strength);
    void demolish(glm::dvec3 at,float radius);
    std::vector<Key> takeLosses(int seed);
    bool hostile(int side) const { return (enemies_ & (1<<side))!=0; }
    float health(Key key) const;
    void tracers(std::vector<weapons::Draw>& out) const;

private:
    enum class Shape { Standing, Crouching, Seated, Tank, Truck, Gun, Jet, Bank, Wreck };
    struct Body {
        JPH::BodyID id;
        Shape shape;
        glm::dvec3 centre{};
        glm::vec3 movement{0.f};
        bool seen=false, rifle=false;
        std::uint32_t ladder=0;
        float aimed=0, yaw=0, pitch=0, flash=0;
    };
    struct Burn {
        glm::dvec3 at;
        bool jet;
        float remaining;
    };
    void ignite(Key key,const Body& body);
    void burn(float dt);
    std::unordered_map<Key,Burn> burning_;
    struct Round {
        glm::dvec3 from, to;
        double age,duration;
        bool shell;
        JPH::BodyID source;
        Key shooter;
    };
    Body& sync(Key key,Shape shape,glm::dvec3 at,glm::vec3 up,float heading);
    void destroy(Body& body);
    void damage(Key key,float fraction,bool player=true);
    void respond(Play& play,float dt);
    void advance(Play& play,float dt);
    phys::World& world_;
    std::unordered_map<Key,Body> bodies_;
    std::unordered_map<Key,float> health_;
    std::vector<Key> losses_;
    std::vector<Round> rounds_;
    int enemies_=0, deaths_=0;
    float warning_=0, rifle_=0, tank_=0;
};

}

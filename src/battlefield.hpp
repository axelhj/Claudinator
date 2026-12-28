#pragma once

#include "battle_map.hpp"
#include "battle_site.hpp"
#include "military_draw.hpp"
#include "vehicle_draw.hpp"
#include "weapons.hpp"

#include <future>
#include <optional>

class People;
class Play;
class Workers;

namespace battle {

class Field {
public:
    explicit Field(const town::Plan& plan);
    Field(const town::Plan& plan,std::optional<Site> site,Workers* worker,double delay);
    const auto& site() const { return site_; }
    const auto& hardware() const { return hardware_; }
    void incoming(std::vector<weapons::Draw>& out,glm::dvec3 eye) const;
    const auto& gunfire() const { return gunfire_; }
    const auto& jetPosition() const { return jet_; }
    void update(Play& play,glm::dvec3 eye,float seconds);
    void drawPeople(const People& people,std::vector<int>& variants,std::vector<glm::dvec3>& feet,
                    std::vector<glm::mat4>& joints) const;
    bool mapUnits(Point player,std::vector<MapUnit>& out);
    void drawPlanes(std::vector<AircraftDraw>& out) const;
    void stage(Play& play,double seconds);
    void inspection(bool troops) { inspection_=troops ? 1 : 2; }
private:
    struct Person {
        Kind kind;
        glm::dvec3 at;
        float heading;
        int side;
        float phase;
        bool moving;
    };
    struct Wall { Point centre,front,size; };
    const town::Plan& plan_;
    std::optional<Site> site_;
    std::unique_ptr<Host> sim_;
    struct Completed;
    std::future<std::shared_ptr<Completed>> pending_;
    Workers* worker_;
    double delay_;
    Turn view_;
    double remaining_=0.;
    std::vector<MilitaryDraw> hardware_;
    std::vector<Person> soldiers_;
    std::vector<AircraftDraw> planes_;
    std::optional<glm::dvec3> jet_;
    std::vector<Wall> walls_;
    std::vector<Event> volley_;
    std::vector<glm::dvec3> gunfire_;
    double clock_=0.;
    float recoil_=0;
    int inspection_=0;
    static std::vector<Wall> streets(const town::Plan& plan,const Site& site);
    void submit();
    bool initialize();
    void settle(Play& play,const Completed* work);
    void advance(Play& play,double seconds);
    void render(glm::dvec3 eye);
    Point soldierPosition(const Unit& unit,Point p) const;
    Point clear(Point p,double radius) const;
    void showKit();
};
}

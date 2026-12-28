#pragma once

#include "battle_host.hpp"
#include "battle_site.hpp"
#include "military_draw.hpp"
#include "vehicle_draw.hpp"
#include "weapons.hpp"

#include <future>
#include <optional>

class People;
class Play;

namespace battle {

class Field {
public:
    explicit Field(const town::Plan& plan);
    const auto& site() const { return site_; }
    const auto& hardware() const { return hardware_; }
    void incoming(std::vector<weapons::Draw>& out,glm::dvec3 eye) const;
    const auto& gunfire() const { return gunfire_; }
    const auto& jetPosition() const { return jet_; }
    void update(Play& play,glm::dvec3 eye,float seconds);
    void drawPeople(const People& people,std::vector<int>& variants,std::vector<glm::dvec3>& feet,
                    std::vector<glm::mat4>& joints) const;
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
    std::future<std::unique_ptr<Host>> pending_;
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
    void step(Play& play,double seconds);
    void render(glm::dvec3 eye);
    Point clear(Point p,double radius) const;
    void showKit();
};
}

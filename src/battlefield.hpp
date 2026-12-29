#pragma once

#include "battle_map.hpp"
#include "battle_crew.hpp"
#include "dugout.hpp"
#include "battle_contact.hpp"
#include "grid.hpp"
#include <unordered_set>
#include "battle_site.hpp"
#include "campaign_state.hpp"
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
    const Dugout* dugout(int workId) const;
    const auto& soldiers() const { return soldiers_; }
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
    friend class Campaign;
    bool retired_=false;
    void retire(Play& play);
    Crew crew_;
    std::unordered_map<int,Dugout> dugouts_;
    std::unordered_set<int> surveyed_;
    void works(Play& play,Point here);
    struct Wall { Point centre,front,size; grid::CellCoord cell; std::uint64_t seed; bool ruined=false; };
    struct Path { Point at; double last; };
    struct Fallen { Person person; double when; };
    std::vector<Fallen> fallen_;
    std::vector<MilitaryDraw> wrecks_;
    std::vector<Key> deferred_;
    std::vector<Loss> losses_;
    int resumeTurn_=0;
    double resumeFraction_=0.;
    std::uint64_t revision_=0;
    std::unordered_set<std::uint64_t> districts_;
    std::unordered_map<Key,Path> paths_;
    void acceptLosses(Play& play);
    void remember(Play& play,const Turn& next);
    void aftermath(glm::dvec3 eye);
    void passengers(const Unit& u,const MilitaryDraw& truck);
    void soldier(const Unit& u,Point p,float heading,bool moving,Play& play);
    void refreshGround(Play& play,Point here);
    Point route(Key k,Point destination,double radius);
    Point tracked(Key k,Point fallback) const;
    bool blocked(Point a,Point b,double radius,const Wall** obstacle=nullptr) const;
    static double radius(Kind kind);
    glm::vec3 normal(Point p,double span) const;
    double floor(Play& play,Point p) const;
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
    struct Jet { Key key; AircraftDraw draw; float heading; bool flying; };
    std::vector<Jet> planes_;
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
    void render(Play& play,glm::dvec3 eye);
    Point formation(const Unit& unit,Point p) const;
    Point clear(Point p,double radius) const;
    void showKit();
};
}

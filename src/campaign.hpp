#pragma once

#include "battlefield.hpp"
#include "campaign_state.hpp"
#include "workers.hpp"

namespace battle {

class Campaign {
public:
    explicit Campaign(const town::Plan& plan);
    Campaign(const town::Plan& plan,std::vector<Site> sites);
    const Field& first() const { return *fields_.front(); }
    const auto& sites() const { return sites_; }
    const Site* site() const { return sites_.empty() ? nullptr : &sites_.front(); }
    const auto& hardware() const { return hardware_; }
    const auto& gunfire() const { return gunfire_; }
    const auto& jetPosition() const { return jet_; }
    void update(Play& play,glm::dvec3 eye,float seconds,bool playing=true);
    const std::vector<MapUnit>& mapUnits(Point player);
    const std::vector<MapUnit>& miniUnits(Point player);
    void incoming(std::vector<weapons::Draw>& out,glm::dvec3 eye) const;
    void drawPeople(const People& people,std::vector<int>& variants,std::vector<glm::dvec3>& feet,
                    std::vector<glm::mat4>& joints) const;
    void drawPlanes(std::vector<AircraftDraw>& out) const;
    void stage(Play& play,double seconds,bool all=false);
    void inspection(bool troops);
    CampaignState checkpoint() const;
    bool restore(const town::Plan& plan,CampaignState state);
private:
    std::vector<Site> sites_;
    std::vector<std::unique_ptr<Field>> fields_;
    void turnover(Play& play);
    std::size_t replacing_=0;
    unsigned nextSeed_=0;
    std::vector<MilitaryDraw> hardware_;
    std::vector<MapUnit> map_;
    std::optional<Point> mapAt_;
    float miniAge_=1.f;
    Point miniAt_{};
    std::vector<glm::dvec3> gunfire_;
    std::optional<glm::dvec3> jet_;
    bool inspecting_=false;
    std::unique_ptr<Workers> worker_; // join before releasing any fronts
    std::future<std::unique_ptr<Field>> next_; // join before releasing the worker
};

}

#pragma once
#include "plan.hpp"
#include "esplanade.hpp"
#include "gen/city_ground.hpp"
#include "gen/city_meadow.hpp"
#include "gen/terrain_mesh.hpp"
#include "parking_sites.hpp"
#include "rural_surface.hpp"
namespace town {
// Sample the same triangle and corner weights as the near terrain mesh.
// Keep the survey and the last quad with the streamed physics cell.
class DrivePaving {
    const Plan& plan_;
    grid::CellCoord cell_;
    gen::CityGround city_;
    gen::greenway::Park park_;
    const double pitch_;
    glm::ivec2 last_{-1,-1};
    float a_=0,b_=0,c_=0,d_=0;
public:
    DrivePaving(const Plan& plan,grid::CellCoord cell)
        : plan_(plan),cell_(cell),city_(plan,cell),park_(gen::greenway::survey(plan,cell)),
          pitch_(grid::kCellSize/gen::cellTerrainQuads(plan.island(),cell,0)) {}

    bool matches(const Plan& plan,grid::CellCoord c) const { return &plan==&plan_ && c==cell_; }

    bool paved(glm::dvec2 p,bool* bareGround=nullptr) {
        if (city_.pavedSquare(p) || park_.driveway(p)) return true;
        if (park_.paved(p)) return false;
        const auto origin=grid::cellOrigin(cell_);
        const auto q=(p-origin)/pitch_;
        const glm::ivec2 index(glm::floor(q));
        if (index!=last_) {
            last_=index;
            const auto corner=origin+glm::dvec2(index)*pitch_;
            a_=city_.paved(corner);
            b_=city_.paved(corner+glm::dvec2(pitch_,0.));
            c_=city_.paved(corner+pitch_);
            d_=city_.paved(corner+glm::dvec2(0.,pitch_));
        }
        const float u=float(q.x-index.x),v=float(q.y-index.y);
        const float blend=u+v<=1.f ? a_+(b_-a_)*u+(d_-a_)*v :
            c_+(d_-c_)*(1.f-u)+(b_-c_)*(1.f-v);
        if (bareGround) *bareGround=blend<.5f;
        return blend>=.5f;
    }
};
inline bool pavedForDriving(const Plan& plan, glm::dvec3 at,std::shared_ptr<DrivePaving>* cache=nullptr,
                            bool* bareGround=nullptr) {
    if (bareGround) *bareGround=false;
    const glm::dvec2 p(at.x, at.z);
    for (const auto& a:abandoned::sites(plan))
        if (std::abs(a.height-at.y)<3. && a.paved(p,.4)) return true;
    if (plan.onAirfield(p,.4))
        for (const auto& field:plan.airfields())
            if (std::abs(field.height-at.y)<3. && field.paved(p,.4)) return true;
    const auto cell = grid::cellAt(p.x, p.y);
    for (const auto& ref : plan.roadsNear(cell, 12).roads) {
        const auto& road = *ref.road;
        if (road.dirt) continue;
        for (std::size_t k = 1; k < road.pts.size(); ++k)
            if (segmentDistance(p, road.pts[k-1], road.pts[k]) <= road.halfCorridor() + .4) {
                const auto& net=plan.roads();
                const bool permanent=ref.seedId<net.roads.size() && &net.roads[ref.seedId]==&road;
                const double y=permanent ? surfaceHeight(plan.island(),net,int(ref.seedId),p) :
                    road.grade ? road.gradeAt(arcLength(road,p)) : roadHeight(plan.island(),p);
                if (std::abs(y - at.y) < 3) return esplanade::paved(road,p);
            }
    }
    constexpr double reach=kTrackHalf+.4;
    for (const Track& track:plan.tracksIn(p-reach,p+reach)) {
        if (glm::any(glm::lessThan(p,track.lo-reach)) || glm::any(glm::greaterThan(p,track.hi+reach))) continue;
        if (dirtTrack(plan,track) || plan.metro().tile(layoutAt(p))) continue;
        for (std::size_t k=1;k<track.pts.size();++k)
            if (segmentDistance(p,track.pts[k-1],track.pts[k])<=reach) return true;
    }
    const auto lots = plan.plotsAt(cell);
    for (const auto& ref : lots.plots) {
        const auto& lot = *ref.plot;
        if (lot.parking == ParkingUse::None) continue;
        const auto delta = p - lot.centre, half = parkingHalf(lot);
        if (std::abs(glm::dot(delta, lot.right())) <= half.x &&
            std::abs(glm::dot(delta, lot.front)) <= half.y) return true;
    }
    const double height=plan.island().ground(p);
    if (std::abs(height-at.y)>3.) return false;
    if (bareGround && (height<=0. || plan.island().inlandWaterLevel(p))) bareGround=nullptr;
    if (!cache) return DrivePaving(plan,cell).paved(p,bareGround);
    if (!*cache || !(*cache)->matches(plan,cell)) *cache=std::make_shared<DrivePaving>(plan,cell);
    return (*cache)->paved(p,bareGround);
}
}                   

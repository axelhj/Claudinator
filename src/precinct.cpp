#include "precinct.hpp"

#include "gen/city_ground.hpp"
#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>
#include <optional>
#include <tuple>

namespace town {
namespace {

using Point=glm::dvec2;
using Sites=std::vector<const Plot*>;

bool available(const Plan& plan,const Plot& p,bool large) {
    if (p.news || p.civic || p.square || p.flex || p.site!=PublicSite::None || p.rowFloors ||
        p.parking!=ParkingUse::None || p.outline.angular() || p.cornerShop || gen::isPark(p)) return false;
    if (p.size.x<(large ? 29.8 : 15.5) || p.size.y<(large ? 23. : 14.)) return false;
    const auto* dealer=plan.showroomIn(grid::cellAt(p.centre.x,p.centre.y));
    return !dealer || dealer->plot!=p.centre;
}

std::optional<Precinct> survey(const Plan& plan,const Plot& p,bool large) {
    Precinct site;
    site.centre=p.centre;
    site.front=p.front;
    site.headquarters=large;
    site.seed=rng::hash(p.seed,0xC0F5,int(p.centre.x),int(p.centre.y));
    site.half=glm::min(glm::vec2{large ? 16.f : 7.5f,large ? 14.f : 8.f},
        .5f*glm::vec2(p.size)-glm::vec2(.5f*Precinct::laneWidth+.65f,2.4f));
    const auto& land=plan.island();
    const float width=site.half.x+Precinct::laneWidth*.5f;
    float low=1e9f,high=-1e9f;
    const auto height=[&](float x,float z) {
        return float(land.ground(site.centre+p.right()*double(x)+p.front*double(z)));
    };
    for (int i=0;i<5;++i) for (int j=0;j<5;++j) {
        const auto h=height(width*(i-2)*.5f,site.half.y*(j-2)*.5f);
        low=std::min(low,h);
        high=std::max(high,h);
        if (low<1.9f || high-low>3.9f) return {};
    }
    const auto atStreet=height(site.half.x,float(p.size.y*.5));
    const float rise=high-atStreet;
    if (std::abs(rise)>.24f*(float(p.size.y*.5)-site.half.y+.7f) ||
        high-height(-.5f*Precinct::laneWidth,site.half.y+.4f)>1.38f) return {};
    site.base=high+.09f;
    site.footing=low-.5f;
    if (large && site.half.y>=11.4f && low>4.f && high-low<1.35f && site.seed%3) {
        // Keep the entire basement in the same terrain patch as the building.
        const auto c=site.centre-grid::cellOrigin(site.cell())+p.right()*double(site.half.x);
        const auto edge=glm::abs(p.right())*2.7+glm::abs(p.front)*double(site.half.y+.2f);
        site.underground=glm::all(glm::greaterThan(c,edge)) &&
                         glm::all(glm::lessThan(c+edge,Point(grid::kCellSize)));
    }
    return site;
}

std::optional<Precinct> reserve(const Plan& plan,Sites lots,Point target,bool large) {
    std::erase_if(lots,[&](const auto* p) { return !available(plan,*p,large); });
    const auto score=[&](const Plot* p) {
        const auto cost=(p->zone==grid::Zone::Industrial ? 180. : 0.)+
                        (large && p->size.y<27.6 ? 65. : 0.);
        return std::tuple(glm::distance(p->centre,target)+cost,p->seed,p->centre.x,p->centre.y);
    };
    std::sort(lots.begin(),lots.end(),[&](auto a,auto b) { return score(a)<score(b); });
    for (auto* p:lots)
        if (auto site=survey(plan,*p,large)) return site;
    return {};
}

Sites lotsIn(const LayoutTile& tile) {
    Sites lots;
    lots.reserve(tile.plots.size());
    for (const auto& plot:tile.plots) lots.push_back(&plot);
    return lots;
}

std::optional<Precinct> districtOffice(const Plan& plan,const LayoutTile& tile) {
    const auto* district=plan.metro().tile(tile.cell);
    if (!district || tile.plots.empty() || tile.use==District::Airport || tile.use==District::Docks) return {};
    if (std::any_of(plan.precincts().begin(),plan.precincts().end(),[&](const auto& site) {
            return layoutAt(site.centre)==tile.cell;
        })) return {};
    if (tile.use!=District::Downtown && rng::hash(plan.seed(),0x5011,tile.cell.x,tile.cell.y)%5==0) return {};
    return reserve(plan,lotsIn(tile),layoutCentre(tile.cell),false);
}

}

void Plan::planPrecincts() {
    // Use pre-surveyed town streets first. In the streaming world this
    // avoids generating every district just to place the initial patrols.
    std::vector<Sites> lots(towns_.size());
    for (const auto& p:plots_) {
        const auto id=std::size_t(hoods_[p.hood].town);
        if (id<lots.size() && !towns_[id].village) lots[id].push_back(&p);
    }
    for (std::size_t i=0;i<towns_.size();++i) {
        const auto& town=towns_[i];
        if (town.village || lots[i].empty()) continue;
        const bool large=town.city || town.population>=60000;
        if (!large && rng::hash(seed(),0x5011,int(town.centre.x),int(town.centre.y))%7==0) continue;
        if (auto site=reserve(*this,std::move(lots[i]),town.centre,large)) precincts_.push_back(*site);
    }
    for (const auto& city:metro_.metros()) {
        const bool large=city.population>=60000;
        if (std::any_of(precincts_.begin(),precincts_.end(),[&](const auto& s) {
            return (!large || s.headquarters) && glm::distance(city.centre,s.centre)<1800.;
        })) continue;
        for (auto centre:city.centres) {
            const auto tile=layout(layoutAt(centre));
            if (!tile) continue;
            const auto site=reserve(*this,lotsIn(*tile),centre,large);
            if (!site) continue;
            precincts_.push_back(*site);
            break;
        }
    }
}

std::vector<Precinct> precinctsIn(const Plan& plan,grid::CellCoord cell,const LayoutTile* tile) {
    std::vector<Precinct> out;
    for (const auto& site:plan.precincts()) if (site.cell()==cell) out.push_back(site);
    if (tile && !tile->plots.empty()) {
        auto& store=*tile->buildings;
        std::call_once(store.officeReady,[&] { store.office=districtOffice(plan,*tile); });
        if (store.office && store.office->cell()==cell) out.push_back(*store.office);
    }
    return out;
}

std::vector<Precinct> precinctsIn(const Plan& plan,grid::CellCoord cell) {
    const auto tile=plan.layout(layoutAt(grid::cellOrigin(cell)+grid::kCellSize*.5));
    return precinctsIn(plan,cell,tile.get());
}

}

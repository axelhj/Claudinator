#pragma once

#include "district_field.hpp"
#include "gen/building_area.hpp"
#include "gen/city_ground.hpp"
#include "layout.hpp"
#include "plan.hpp"
#include "urban_frontage.hpp"

namespace town::blocks {

// Split only after the road, park, utility and neighbouring-plot
// exclusions. Every new door keeps the same street, verge and depth.
// Every new plot stays inside the original rectangle.
inline int addressCount(const Plot& p,const Neighbourhood& h) {
    if (p.compact || p.cornerShop || p.outline.angular() || p.square || p.civic || p.news ||
        p.flex || p.site!=PublicSite::None || p.parking!=ParkingUse::None || gen::isPark(p) ||
        h.village || h.archipelago || p.verge>=3.f || p.size.y<10.5) return 1;
    double width;
    switch (p.zone) {
        case grid::Zone::Downtown:
            // Keep the large tower sites, along with occasional whole
            // office frontage and the broader historic merchant houses.
            if (p.size.x>41. || (!p.rowFloors && p.size.x>=17. && p.size.y>=18. && p.seed%5==0)) return 1;
            // A shop house fits a door and a display bay. Older lofts
            // can lose 1.5 m per side to setbacks and still need a clear
            // interior width over 4 m for their stairs.
            // Shallow blocks need more street frontage. Allow both
            // side joints and the deepest front and rear setbacks of
            // the stone rows before counting complete addresses.
            width=std::max(h.oldTown ? 7.1 : 5.35,.08+(gen::kMinApartmentArea+.01)/(p.size.y-1.64));
            break;
        case grid::Zone::Residential:
            if (p.size.x>41. || p.size.y<14.) return 1;
            width=7.6;
            break;
        case grid::Zone::Office: width=16.8; break;
        case grid::Zone::Industrial:
            if (p.tight || p.size.y<22.) return 1;
            width=27.5;
            break;
        default: return 1;
    }
    const double gap=h.mediterranean ? .68 : 0.;
    return std::clamp(int((p.size.x+gap)/(width+gap)),1,4);
}

inline void compactFrontages(std::vector<Plot>& plots,const LayoutTile& tile,const DistrictField& field,
                              const MetroPark* park) {
    std::vector<Plot> result;
    std::size_t first=0;
    for (std::size_t k=0;k<plots.size();++k) {
        const auto& p=plots[k];
        if (p.hood<=0 || !field.sample(p.centre).compact) continue;
        const auto& h=tile.hoods[p.hood];
        const int count=addressCount(p,h);
        if (count==1) continue;
        const double gap=h.mediterranean ? .68 : 0.;
        const double step=(p.size.x+gap)/count;
        // Leave the entire parent intact where a division would move
        // an address across the district's density boundary.
        const auto span=p.right()*(.5*step*(count-1));
        if (!field.sample(p.centre-span).compact || !field.sample(p.centre+span).compact) continue;
        // The middle of a child lot can lie deeper inside a curved
        // park boundary than the centre of its surveyed parent.
        if (park) {
            bool intrudes=false;
            for (int j=0;j<count && !intrudes;++j) {
                auto child=p;
                child.centre+=p.right()*(step*(j+.5-.5*count));
                child.size.x=step-gap;
                intrudes=park->coverage(child.centre)>.30f;
                for (int i=0;i<4 && !intrudes;++i) intrudes=park->coverage(child.corner(i))>.46f;
            }
            if (intrudes) continue;
        }
        if (!first) result.reserve(2*plots.size());
        result.insert(result.end(),plots.begin()+std::ptrdiff_t(first),plots.begin()+std::ptrdiff_t(k));
        first=k+1;
        const auto key=rng::hash(p.seed,0xF5A3,int(p.centre.x),int(p.centre.y));
        // Preserve the ordering along the street for shared walls
        // between this terrace and the houses either side of it.
        const bool reverse=k && glm::dot(plots[k-1].centre-p.centre,p.right())>0.;
        for (int i=0;i<count;++i) {
            const int j=reverse ? count-1-i : i;
            auto lot=p;
            lot.centre+=p.right()*(step*(j+.5-.5*count));
            lot.size.x=step-gap;
            lot.compact=true;
            lot.seed=rng::hash(key,j);
            if (j>0) lot.shared&=~Plot::kSharedLeft;
            if (j+1<count) lot.shared&=~Plot::kSharedRight;
            if (lot.zone==grid::Zone::Downtown && !h.oldTown && !lot.rowFloors)
                lot.rowFloors=std::uint8_t(streetStoreys(h,key,lot.seed,false));
            result.push_back(lot);
        }
    }
    if (!first) return;
    result.insert(result.end(),plots.begin()+std::ptrdiff_t(first),plots.end());
    plots=std::move(result);
}

}

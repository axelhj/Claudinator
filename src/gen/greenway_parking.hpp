#pragma once

#include "gen/city_meadow.hpp"
#include "parking_sites.hpp"
#include "plan.hpp"
#include "rng.hpp"

namespace gen::greenway {

bool Park::driveway(Point p,double margin) const {
    if (!parking) return false;
    const auto d=p-parking->centre;
    const auto span=town::parkingHalf(*parking)+margin;
    const double x=std::abs(glm::dot(d,parking->right())),z=glm::dot(d,parking->front);
    // Projecting the outer lip back from world coordinates can put it a
    // few nanometres beyond the apron in distant provinces.
    return (x<=span.x && std::abs(z)<=span.y) ||
           (x<=3.85+margin && z>=0. && z<=apron+margin+1.e-8);
}

// Use the same kerb as a gate, facing the road. Only the asphalt apron
// crosses the verge. The pedestrian route stays clear of the parking bays.
inline void placeParking(Park& park,auto& sites,const town::Plan& plan,grid::CellCoord cell) {
    const auto mid=park.origin+grid::kCellSize*.5;
    const auto& land=plan.island();
    const auto inside=[&](Point p,double room) {
        return glm::all(glm::lessThan(glm::abs(p-mid),Point(grid::kCellSize*.5-room)));
    };
    for (const auto& gate:park.paths) {
        if (!gate.sidewalk || !inside(gate.to,3.)) continue;
        const auto front=glm::normalize(gate.to-gate.from);
        for (const auto& street:sites.kerbs()) {
            const auto gap=street.bulb ? glm::distance(gate.to,street.b) :
                           town::segmentDistance(gate.to,street.a,street.b);
            if (std::abs(gap-street.edge+.21)>.01) continue;
            const double length=glm::distance(street.a,street.b);
            const auto along=(street.b-street.a)/length;
            if (!street.bulb && std::abs(glm::dot(front,along))>.001) continue;
            const auto start=glm::dot(gate.to-street.a,along);
            const auto seed=rng::hash(gate.id,0xF367);
            for (int i=0;i<6;++i) for (int side:{-1,1}) {
                town::Plot lot;
                const double sign=seed&1 ? side : -side;
                Point axis;
                if (street.bulb) {
                    const double a=(1.16+i*.18)*sign;
                    axis=street.b;
                    lot.front=front*std::cos(a)+Point(-front.y,front.x)*std::sin(a);
                    if (glm::dot(lot.front,along)>-.55) continue;
                } else {
                    const double t=start+(18.+9.*i)*sign;
                    if (t<13. || t>length-13.) continue;
                    axis=street.a+t*along;
                    lot.front=front;
                }
                lot.size={21.,20.};
                lot.seed=seed;
                lot.parking=town::ParkingUse::Surface;
                const double depth=street.edge+lot.size.y*.5+3.;
                lot.centre=axis-lot.front*depth;
                const double apron=depth-street.pavement+(street.bulb ? 1.75 : .8);
                const auto entry=lot.centre+lot.front*apron;
                if (!inside(lot.centre,16.) || !inside(entry,8.)) continue;
                if (plan.waterReserved(lot.centre,18.) || plan.nearRail(lot.centre,19.)) continue;
                const auto [low,high]=town::parkingHeights(land,lot);
                if (high-low>.95 || std::abs(high-town::roadHeight(land,entry))>.55) continue;
                bool clear=true;
                for (int z=-11;z<=int(std::ceil(apron)) && clear;z+=2) {
                    const int reach=z<=11 ? 11 : 5;
                    for (int x=-reach;x<=reach;x+=2) {
                        const auto p=lot.centre+lot.right()*double(x)+lot.front*double(z);
                        if (!sites.open(p,street.id) || park.paved(p,1.5)) { clear=false; break; }
                    }
                }
                if (!clear) continue;
                const auto& walks=plan.waterfronts();
                for (auto id:walks.in(cell)) if (const auto* walk=walks.find(plan,id))
                    if (!walk->clearOfGates(lot.centre,22.)) clear=false;
                if (!clear) continue;
                park.parking=lot;
                park.apron=apron;
                return;
            }
        }
    }
}

} // namespace gen::greenway

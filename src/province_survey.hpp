#pragma once

#include "province.hpp"
#include "regions.hpp"
#include "airfields.hpp"

namespace town::province {

inline RegionFrame window(RegionFrame f,Key key) {
    f.streaming=true;
    f.province=key;
    f.neighbours=15;
    return f;
}

// Keep 32 km of geography around a landing. The two independent axes
// select one tile in the interior, two along a seam, four at a corner.
inline RegionFrame around(RegionFrame f,Point p) {
    f=window(f,cell(p));
    const auto d=p-centre(f.province);
    constexpr double edge=.5*span-32000.;
    f.neighbours=(d.x< -edge ? 1 : d.x>edge ? 2 : 0) |
                 (d.y< -edge ? 4 : d.y>edge ? 8 : 0);
    return f;
}
inline bool covers(const RegionFrame& f,Point p,double margin=0.) {
    return !f.streaming || (glm::all(glm::greaterThan(p-margin,lower(f))) &&
                            glm::all(glm::lessThan(p+margin,upper(f))));
}

// Preserve a generous overlap for handoffs. A full nine-tile survey
// can serve five times the former local travel area without a reload.
inline constexpr double fullReach=span*1.118033988749895;
inline bool leaving(const RegionFrame& f,Point p,double ahead=0.) {
    if (!f.streaming) return false;
    if (f.neighbours==15) {
        const auto d=glm::abs(p-centre(f.province));
        return std::max(d.x,d.y)+ahead>fullReach;
    }
    return !covers(f,p,8500.+ahead);
}
inline bool localDestination(const RegionFrame& f,const Passage& to) {
    return f.id==to.region && !leaving(f,to.local);
}

terrain::Island terrainBase(const RegionFrame&);
RegionFrame startingWindow(RegionFrame frame);
RegionFrame startingArea(RegionFrame frame);
inline bool hostsStarter(const RegionFrame& frame,Point settlement) {
    return !frame.streaming || cell(settlement)==startingWindow(frame).province;
}
double wildShare(const terrain::Island&,Key key);
bool wilderness(const terrain::Island&,Point p);
Sketch survey(const terrain::Island&,Key key,bool connections=true);
void surveyFields(const terrain::Island&,Sketch&,std::vector<Airfield>& fields);
class Continent;
std::vector<Sketch> windowSurvey(const terrain::Island&,const RegionFrame&,std::vector<Airfield>& fields,
                                 const Continent* continent=nullptr);
inline std::vector<Sketch> windowSurvey(const terrain::Island& land,Key key,std::vector<Airfield>& fields) {
    return windowSurvey(land,window({},key),fields);
}

}

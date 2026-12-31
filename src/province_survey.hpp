#pragma once

#include "province.hpp"
#include "regions.hpp"
#include "airfields.hpp"

namespace town::province {

inline RegionFrame window(RegionFrame f,Key key) {
    f.streaming=true;
    f.province=key;
    return f;
}
inline RegionFrame around(RegionFrame f,Point p) { return window(f,cell(p)); }
inline bool covers(const RegionFrame& f,Point p,double margin=0.) {
    const Point d=glm::abs(p-centre(f.province));
    return !f.streaming || std::max(d.x,d.y)+margin<1.5*span;
}

inline bool leaving(const RegionFrame& f,Point p) {
    const auto d=glm::abs(p-centre(f.province));
    return f.streaming && std::max(d.x,d.y)>span*.5+2400.;
}
inline bool localDestination(const RegionFrame& f,const Passage& to) {
    return f.id==to.region && (!f.streaming || f.province==cell(to.local));
}
terrain::Island terrainBase(const RegionFrame&);
RegionFrame startingWindow(RegionFrame frame);
inline bool hostsStarter(const RegionFrame& frame,Point settlement) {
    return !frame.streaming || cell(settlement)==startingWindow(frame).province;
}
double wildShare(const terrain::Island&,Key key);
bool wilderness(const terrain::Island&,Point p);
Sketch survey(const terrain::Island&,Key key,bool connections=true);
void surveyFields(const terrain::Island&,Sketch&,std::vector<Airfield>& fields);
std::vector<Sketch> windowSurvey(const terrain::Island&,Key key,std::vector<Airfield>& fields);

}

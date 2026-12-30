#pragma once

#include "province.hpp"
#include "regions.hpp"
#include "airfields.hpp"

namespace town::province {

// Chart coordinates never change when the planning window moves.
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

// The outer ring leaves a full province of runway while a player moves.
// A narrow overlap avoids repeated transfers on roads following a border.
inline bool leaving(const RegionFrame& f,Point p) {
    const auto d=glm::abs(p-centre(f.province));
    return f.streaming && std::max(d.x,d.y)>span*.5+2400.;
}
inline bool localDestination(const RegionFrame& f,const Passage& to) {
    return f.id==to.region && (!f.streaming || f.province==cell(to.local));
}
terrain::Island terrainBase(const RegionFrame&);
RegionFrame startingWindow(RegionFrame frame);
// A chart's chosen starting settlement remains the same in every
// overlapping survey. Distant windows have no duplicate mission hub.
inline bool hostsStarter(const RegionFrame& frame,Point settlement) {
    return !frame.streaming || cell(settlement)==startingWindow(frame).province;
}
double wildShare(const terrain::Island&,Key key);
bool wilderness(const terrain::Island&,Point p);
Sketch survey(const terrain::Island&,Key key,bool connections=true);
void surveyFields(const terrain::Island&,Sketch&,std::vector<Airfield>& fields);
std::vector<Sketch> windowSurvey(const terrain::Island&,Key key,std::vector<Airfield>& fields);

} // namespace town::province

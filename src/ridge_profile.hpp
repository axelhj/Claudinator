#pragma once

#include "mountain_grade.hpp"
#include "ridge_search.hpp"

namespace town::mountain::ridge {

struct Grade {
    RoadProfile profile;
    std::vector<double> arc{0.};
    double cut=0.,fill=0.,highest=0.;
};

inline Grade surveyGrade(const terrain::Island& land,const std::vector<Point>& line,Point ends) {
    Grade result;
    auto& arc=result.arc;
    arc.reserve(line.size());
    for (std::size_t k=1;k<line.size();++k) arc.push_back(arc.back()+glm::distance(line[k-1],line[k]));
    const double length=arc.back();
    const int count=int(std::ceil(length/kGradeStep));
    const auto at=[&](int i) {return std::min(length,i*kGradeStep);};
    std::vector<double> ground;
    ground.reserve(count+1);
    std::size_t seg=1;
    for (int i=0;i<=count;++i) {
        const double s=at(i);
        while (seg+1<line.size() && arc[seg]<s) ++seg;
        const double t=(s-arc[seg-1])/(arc[seg]-arc[seg-1]);
        ground.push_back(land.ground(glm::mix(line[seg-1],line[seg],t))+.16);
    }

    // The upper envelope would only add fill. Its dual would excavate
    // every obstacle. Both have bounded grade, as does a blend of them.
    constexpr double limit=.106;
    auto upper=ground,lower=ground;
    const auto project=[&](int i,int j) {
        const double dh=limit*std::abs(at(i)-at(j));
        upper[i]=std::max(upper[i],upper[j]-dh);
        lower[i]=std::min(lower[i],lower[j]+dh);
    };
    for (int i=1;i<=count;++i) project(i,i-1);
    for (int i=count-1;i>=0;--i) project(i,i+1);
    const auto pin=[&](double h,int i) {
        const double a=limit*at(i),b=limit*(length-at(i));
        return std::clamp(h,std::max(ends.x-a,ends.y-b),std::min(ends.x+a,ends.y+b));
    };
    for (int i=0;i<=count;++i)
        upper[i]=pin(glm::mix(lower[i],upper[i],.688),i);

    // Smooth short crests and sags. A final interpolation keeps the
    // fractional last interval exactly on the second road's centreline.
    auto& grade=result.profile.grade;
    grade.reserve(count+1);
    for (int i=0;i<=count;++i) {
        double sum=0.;
        for (int k=-6;k<=6;++k) sum+=upper[std::clamp(i+k,0,count)];
        const double blended=pin(sum/13.,i);
        const double run=i ? at(i)-at(i-1) : kGradeStep;
        const double h=i ? grade.back()+glm::clamp((blended-grade.back())/run,-.109,.109)*kGradeStep : ends.x;
        grade.push_back(float(h));
        result.highest=std::max(result.highest,blended);
        result.cut=std::max(result.cut,ground[i]-blended);
        result.fill=std::max(result.fill,blended-ground[i]);
    }
    return result;
}

// Survey each bearing on the centreline. A deep ravine can be narrower
// than the usual 38 m span or cut into one side of the road. In both
// cases it needs a deck even if one girder enters the rock at its edge.
inline std::vector<Viaduct> supports(const terrain::Island& land,const std::vector<Point>& line,
                                      const Grade& grade,std::size_t road) {
    std::vector<Viaduct> decks;
    const auto& arc=grade.arc;
    std::size_t start=0;
    double peak=0.,longest=0.;
    const auto headroom=[&](Point p,Point side,double level) {
        const double centre=land.ground(p);
        if (level-centre>7.5 || level-centre<=2.9) return level-centre;
        return level-std::max({centre,land.ground(p+side),land.ground(p-side)});
    };
    for (std::size_t i=1;i<line.size();++i) {
        const auto d=glm::normalize(line[i]-line[i-1]);
        const Point side(-d.y*4.55,d.x*4.55);
        const auto bearing=(arc[i-1]+arc[i])*.5;
        const double gap=arc[i-1]>55. && arc.back()-arc[i]>55. ?
            headroom((line[i-1]+line[i])*.5,side,grade.profile.baseHeight(bearing)) : 0.;
        if (gap>2.9) {
            if (!start) start=i-1;
            peak=std::max(peak,gap);
            longest=std::max(longest,arc[i]-arc[i-1]);
            continue;
        }
        if (!start) continue;
        const auto end=i-1;
        if (end>start+1 && peak>7.5 && arc[end]-arc[start]>(peak>12. ? 12. : 38.)) {
            Viaduct deck;
            deck.road=road;
            deck.crossing=true;
            deck.s0=arc[start]; deck.s1=arc[end];
            deck.h0=grade.profile.baseHeight(deck.s0);
            deck.h1=grade.profile.baseHeight(deck.s1);
            // Seat the girders within three metres of the cliff rather
            // than supporting the last twenty metres on tall fill.
            deck.ramp=std::min(2.,.045*(deck.s1-deck.s0));
            deck.a0=deck.s0+deck.ramp;
            deck.a1=deck.s1-deck.ramp;
            // Snap every pier to a surveyed midpoint, balancing the
            // bays without exceeding the permitted girder span.
            const auto stride=std::max<std::size_t>(1,std::size_t(kPierSpacing/longest));
            const auto steps=end-start-1;
            const auto bays=(steps+stride-1)/stride;
            for (std::size_t k=0;k<=bays;++k) {
                const auto j=start+(k*steps+bays/2)/bays;
                deck.piers.push_back((arc[j]+arc[j+1])*.5);
            }
            decks.push_back(std::move(deck));
        }
        start=0;
        peak=longest=0.;
    }
    return decks;
}

}

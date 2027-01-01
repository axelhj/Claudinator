#pragma once

#include "mountain_grade.hpp"
#include "ridge_search.hpp"

namespace town::mountain::ridge {

struct Grade {
    RoadProfile profile;
    std::vector<double> arc{0.},minimum;
    double cut=0.,fill=0.,highest=0.,tallMetres=0.,deepMetres=0.;
};

// A long traverse can drop sharply into a narrow ravine and immediately
// climb out again. Span the deepest suitable notch on the existing line.
// Tie both ends to rock and keep the deck flatter than the approaches.
inline void spanRavine(const std::vector<double>& ground,std::vector<double>& level) {
    std::size_t start=0,end=0;
    double best=14.;
    for (std::size_t i=48;i+144<level.size();i+=3) {
        if (ground[i]<1250. || std::abs(level[i]-ground[i])>1.) continue;
        for (std::size_t length:{60,78,96}) {
            const auto j=i+length;
            if (std::abs(level[j]-ground[j])>1. ||
                std::abs(level[i]-level[j])>.075*length*kGradeStep) continue;
            const auto middle=i+length/2;
            const double rise=.5*(level[i]+level[j])-ground[middle];
            if (rise<=best || rise>34.) continue;
            bool clear=true;
            for (std::size_t k=i+1;k<j;++k) {
                const double chord=glm::mix(level[i],level[j],double(k-i)/length);
                if (level[k]>chord || chord-ground[k]>38.) { clear=false; break; }
            }
            if (clear) start=i,end=j,best=rise;
        }
    }
    for (std::size_t k=start+1;k<end;++k)
        level[k]=glm::mix(level[start],level[end],double(k-start)/(end-start));
}

inline Grade surveyGrade(const terrain::Island& land,const std::vector<Point>& line,Point ends,
                         double limit=.178,bool alpine=false) {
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

    // Prefer a flowing ascent, but calculate the lowest legal vertical
    // alignment separately. It accounts for the excavation limit of each
    // rock tooth and the distance needed to reach either junction.
    const double preference=std::min(.164,limit);
    auto upper=ground,lower=ground;
    auto& rock=result.minimum;
    rock.reserve(count+1);
    for (double h:ground) rock.push_back(h-68.);
    rock.front()=ends.x;
    rock.back()=ends.y;
    const auto project=[&](int i,int j) {
        const double ds=std::abs(at(i)-at(j));
        upper[i]=std::max(upper[i],upper[j]-ds*preference);
        lower[i]=std::min(lower[i],lower[j]+ds*preference);
        rock[i]=std::max(rock[i],rock[j]-ds*limit);
    };
    for (int i=1;i<=count;++i) project(i,i-1);
    for (int i=count-1;i>=0;--i) project(i,i+1);
    const auto pin=[&](double h,int i,double slope) {
        const double a=slope*at(i),b=slope*(length-at(i));
        return std::clamp(h,std::max(ends.x-a,ends.y-b),std::min(ends.x+a,ends.y+b));
    };
    for (int i=0;i<=count;++i) {
        // Sit near the lower envelope through shallow hollows. Through
        // a deeper notch, pay for a bridge before exhausting the rock
        // allowance on the next shoulder.
        const double room=upper[i]-lower[i];
        const double offset=.245*room+.19*std::max(0.,room-28.);
        upper[i]=std::max(rock[i],pin(lower[i]+offset,i,preference));
    }

    int last=0;
    for (int i=1;i<=count;++i) {
        if (upper[i]-ground[i]<.8) last=i;
        if (at(i)-at(last)<420.) continue;
        int best=0;
        double score=1.e12;
        for (int j=last+1;j<i;++j) {
            const double advance=at(j)-at(last);
            if (advance<64. || rock[j]-ground[j]>.2) continue;
            double lowerBy=0.,miss=0.;
            for (int k=j-3;k<=std::min(j+3,count);++k) {
                lowerBy=std::max(lowerBy,upper[k]-ground[k]);
                miss=std::max(miss,rock[k]-ground[k]);
            }
            const double cost=lowerBy+15.*miss+.18*std::abs(advance-343.);
            if (cost<score) score=cost,best=j;
        }
        // If the whole ravine is out of reach, the horizontal alignment
        // must change. The span check below will flag that stretch.
        if (!best) { last=i; continue; }
        for (int j=best-3;j<=std::min(best+3,count);++j)
            upper[j]=std::max(rock[j],std::min(upper[j],ground[j]-1.4));
        last=best;
    }
    const auto settle=[&](int i,int j) {
        upper[i]=std::min(upper[i],upper[j]+limit*std::abs(at(i)-at(j)));
    };
    for (int i=1;i<=count;++i) settle(i,i-1);
    for (int i=count-1;i>=0;--i) settle(i,i+1);

    if (alpine) spanRavine(ground,upper);

    // A hard clearance clamp after filtering would turn a rock tooth
    // back into a launch ramp. The 68 m excavation budget leaves room
    // for the filter (at 20.2% grade a sharp crest loses at most 4.24 m).
    // Reflect the approach through each mouth to preserve both junction
    // heights without a kink, including a fractional last grade step.
    for (int i=0;i<=count;++i) upper[i]=pin(upper[i],i,limit);
    const auto sample=[&](double s) {
        const auto i=std::clamp(int(s/kGradeStep),0,count-1);
        return glm::mix(upper[i],upper[i+1],(s-at(i))/(at(i+1)-at(i)));
    };
    const auto extend=[&](double s) {
        if (s<0.) return 2.*ends.x-sample(-s);
        if (s>length) return 2.*ends.y-sample(2.*length-s);
        return sample(s);
    };
    auto& grade=result.profile.grade;
    grade.reserve(count+1);
    for (int i=0;i<=count;++i) {
        double sum=0.;
        if (i>=10 && i+10<count) {
            for (int k=i-10;k<=i+10;++k) sum+=upper[k];
        } else {
            for (int k=-10;k<=10;++k) sum+=extend(at(i)+k*kGradeStep);
        }
        const double blended=sum/21.;
        const double run=i ? at(i)-at(i-1) : kGradeStep;
        const double h=i ? grade.back()+glm::clamp((blended-grade.back())/run,-limit,limit)*kGradeStep : ends.x;
        grade.push_back(float(h));
        result.highest=std::max(result.highest,blended);
        result.cut=std::max(result.cut,ground[i]-blended);
        result.fill=std::max(result.fill,blended-ground[i]);
        if (blended-ground[i]>25.) result.tallMetres+=run;
        if (ground[i]-blended>25.) result.deepMetres+=run;
    }
    return result;
}

inline std::vector<Viaduct> supports(const terrain::Island& land,const std::vector<Point>& line,
                                      const Grade& grade) {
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
        constexpr auto edge=kPassWidth*.5+.55;
        const Point side(-d.y*edge,d.x*edge);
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
        // Short depressions may take a bank, but even a narrow gully
        // needs a deck if the road would otherwise float above the rock.
        if (end>start+1 && peak>7.5 && arc[end]-arc[start]>(peak>9.2 ? 8. : 38.)) {
            Viaduct deck;
            deck.crossing=true;
            deck.s0=arc[start]; deck.s1=arc[end];
            deck.h0=grade.profile.baseHeight(deck.s0);
            deck.h1=grade.profile.baseHeight(deck.s1);
            deck.ramp=std::min(2.,.045*(deck.s1-deck.s0));
            deck.a0=deck.s0+deck.ramp;
            deck.a1=deck.s1-deck.ramp;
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

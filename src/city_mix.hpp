#pragma once

#include "metro.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace town {

// The strongest sites tend to have the largest survey populations because
// both draws come from the same sequence. Independently retain 40% of
// the biggest metros and give 30% each half or a quarter of the area.
inline int urbanPopulation(std::uint64_t id,int catchment) {
    if (catchment<850000) return catchment;
    const auto size=rng::hash(id,0xC175)%10;
    return catchment/(size<4 ? 1 : size<7 ? 2 : 4);
}

// A minority of cities have one survey grid all the way out to the
// suburbs. The same historic character as the old market quarters makes
// this more likely. Keep the decision independent of the loaded window.
inline bool continuousGrid(std::uint64_t id,int population) {
    return population>=60000 && rng::hash(id,0xC177)%(id%3==1 ? 3 : 12)==0;
}

// The survey id survives a change of map window, road clipping and
// terrain adjustments to the final market location. Draw one character
// for the entire settlement before assigning any individual districts.
struct CityMix {
    double scale,flats,factoryEdge,estate;
    bool midtown,shops,industry;
    int centres;
    explicit CityMix(std::uint64_t id,int population) {
        Rng r(rng::hash(id,0xC176));
        scale=population>=600000 ? r.uniform(10.55f,11.82f) : r.uniform(9.55f,12.85f);
        flats=r.uniform(.426f,.509f);
        factoryEdge=r.uniform(.50f,.79f);
        estate=r.uniform(.09f,.29f);
        const auto style=r.below(9);
        midtown=population>=850000 || (style!=1 && style!=4 && style!=5 && style!=8);
        shops=style!=2 && style!=5 && style!=7;
        industry=style!=3 || population>=360000;
        if (style==4 || style==7) estate=0.;
        if (style==6) factoryEdge=.405;
        if (style==8) flats+=.069;
        centres=1+int(population>1150000 && midtown && r.chance(.65f));
    }

    // One compact business centre. Flats follow two spurs out towards
    // the suburbs. Keep freight yards together around a flatter side of
    // the outer bypass, with breaks where land rises or drains poorly.
    District use(double distance,double sector,std::uint64_t lot,double grade) const {
        const double bearing=std::cos(sector);
        if (midtown && (distance<.19 || (distance<.28 && lot%5==1))) return District::Midtown;
        if (shops && distance>.19 && distance<.48 && bearing>.68 && lot%4)
            return District::Commercial;
        if (industry && distance>.435 && distance<1.01 && bearing>factoryEdge && grade<.119)
            return District::Industrial;
        const double spur=std::max(0.,1.-std::abs(std::cos(sector+.32))*3.8);
        if (distance<flats+.245*spur+.049*std::sin(sector*3.)) return District::InnerResidential;
        if (estate>0. && (grade>.12 || double(lot%100)*.01<estate)) return District::Upscale;
        return District::Suburb;
    }
};

}

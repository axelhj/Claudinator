#pragma once

#include "noise.hpp"
#include "geography.hpp"
#include "rng.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace terrain::belts {

// The whole chain is surveyed before siting towns or routing roads.
// Move the lattice off the provincial axes. Each cell has at most one
// chain. Rare long ranges can reach two more cells in either direction.
inline constexpr double pitch=208000.;
using Point=glm::dvec2;

struct Chain {
    Point centre,axis;
    double length,width,summit;
    std::uint64_t salt;
    bool tundra;

    static Chain draw(std::uint64_t seed,glm::ivec2 cell,bool distant=false) {
        const auto key=rng::hash(seed,0xA7BE,cell.x,cell.y);
        // Only one chain in 32 can extend to a second neighbour.
        // Skip the geography survey for the other distant cells.
        const bool longRange=(key>>59)==0;
        if (distant && !longRange) return {};
        Rng random(key);
        const Point middle=(Point(cell)+.5)*pitch;
        const Point at(.6*middle.x-.8*middle.y,.8*middle.x+.6*middle.y);
        if (!random.chance(float(.60*geography::at(seed,at).mountains))) return {};
        const auto kind=random.below(7);
        const double summit=kind==0 ? random.uniform(6400,7950) :
                            kind==6 ? random.uniform(1000,4000) : random.uniform(2050,3980);
        const Point centre=(Point(cell)+Point{random.uniform(.11f,.89f),random.uniform(.11f,.89f)})*pitch;
        const double bearing=random.uniform(0.f,3.141593f);
        const double halfLength=longRange ? random.uniform(295000,405000) : random.uniform(87000,125000);
        const double halfWidth=longRange ? random.uniform(82000,120000) : random.uniform(39000,64500);
        return {centre,{std::sin(bearing),std::cos(bearing)},halfLength,halfWidth,summit,key,kind==5};
    }
};

// Repeated samples within a road survey or terrain mesh share the
// neighbourhood. The result depends only on the world seed and cell.
struct Vicinity {
    std::uint64_t seed;
    glm::ivec2 cell;
    std::array<Chain,25> chains;
    int count;
    bool ready;

    static const Vicinity& around(std::uint64_t seed,Point p) {
        static constinit thread_local Vicinity cache{};
        const auto cell=glm::ivec2(glm::floor(p/pitch));
        if (cache.ready && cell==cache.cell && seed==cache.seed) return cache;
        cache.ready=true;
        cache.seed=seed;
        cache.cell=cell;
        cache.count=0;
        for (int z=-2;z<=2;++z) for (int x=-2;x<=2;++x) {
            const auto c=Chain::draw(seed,cell+glm::ivec2(x,z),std::abs(z)==2 || std::abs(x)==2);
            if (c.length==0.) continue;
            const auto near=glm::clamp(c.centre,Point(cell)*pitch,Point(cell+1)*pitch);
            if (glm::distance(c.centre,near)<c.length) cache.chains[cache.count++]=c;
        }
        return cache;
    }
};

inline Point rotate(Point at) {
    return {.6*at.x+.8*at.y,-.8*at.x+.6*at.y};
}

struct Shape {
    double rise{},cold{},pine{},crags{};

    // Two ridges can meet on a slope. Keep their upper envelope, but
    // fade the surface detail across the divide to avoid a vertical seam.
    void merge(Shape other) {
        if (other.rise<=0.) return;
        const double t=glm::smoothstep(.38,.62,other.rise/(rise+other.rise));
        rise=std::max(rise,other.rise);
        cold=glm::mix(cold,other.cold,t);
        pine=glm::mix(pine,other.pine,t);
        crags=glm::mix(crags,other.crags,t);
    }
};

// A high chain is cut across its axis by glacial valleys. The hanging
// side valleys narrow at the divide. Their heads meet at uneven saddles
// while the outer flanks descend to broad, sometimes forested floors.
// All major cuts are in the initial survey, so a road can follow them.
inline double alpineRise(const Chain& c,Point q,Point local,double base,double rise,double detail) {
    const auto salt=c.salt;
    const double giant=glm::smoothstep(3600.,6400.,c.summit);
    const double scale=glm::mix(.61,1.,giant);
    // Mix long knife edges, broken summits and smoother glaciated domes.
    const double rugged=double((salt>>7)&255)/255.;
    const double pitch=scale*(16800.+36.*double((salt>>16)&255));
    const auto p=q/scale;
    // Tributary glaciers in rugged high ranges diverge along the
    // flanks. Bending the sampling domain keeps adjoining catchments
    // continuous and breaks up the repeated parallel spurs on the map.
    const double fan=giant*glm::smoothstep(.20,.80,rugged)*glm::smoothstep(4000.,24400.,glm::length(q));
    const double drift=fan>0. ? fan*(13800.*noise::gradient(salt+9,p/23000.)+
                                          5700.*noise::gradient(salt+10,p/9800.)) : 0.;
    const double u=q.x+.16*q.y+scale*2170.*noise::gradient(salt+5,p/10400.)+drift;
    const double v=q.y+.19*(local.y-q.y)+scale*2360.*noise::gradient(salt+6,p/11500.);
    const int cell=int(std::floor(u/pitch));
    Rng valley(rng::hash(salt,0xF10D,cell));
    const double axis=valley.uniform(.415f,.585f);
    const double opening=valley.uniform(.30f,.40f);
    const double throat=valley.uniform(.48f,.78f);
    const double side=valley.uniform(-.45f,.45f);
    const double mouth=glm::smoothstep(.04,.67,std::abs(v/pitch+side));
    // The slot and its slope both vanish before the next drainage cell.
    const double bank=std::abs(u/pitch-cell-axis)/(opening*(.83+.17*mouth));
    const double slot=1.-glm::smoothstep(.04+.16*mouth,1.,bank);
    const double bed=slot*glm::mix(throat,.995,mouth);
    const double face=1.-std::exp(-std::abs(v)/(scale*(v>0. ? 6650. : 10800.)));
    const double divide=std::abs(noise::gradient(salt+7,Point(u,v)/Point(10700.,6100.)/scale));
    const double hanging=glm::smoothstep(.12,.83,divide)*(.11+.18*rugged);
    const double cut=face*(.26+.19*rugged)+hanging;
    double notch=glm::mix(cut,1.,bed);
    if (detail>0.) {
        const auto shelf=Point(u+.23*v,v-.38*u)/scale;
        const double ledge=std::abs(noise::gradient(salt+3,shelf/Point(5200.,2180.)));
        const double spur=std::abs(noise::gradient(salt+4,Point(u,v)/Point(1740.,3600.)/scale));
        notch+=detail*(1.-notch)*(.08+.07*rugged)*(ledge+.54*spur);
    }
    // Vary the bed along its length. Approach the lowlands without a
    // step or an uphill lip across the outlet of a descending valley.
    const double foot=835.+85.*noise::gradient(salt+8,q/20500.)+125.*slot*(1.-mouth);
    const double available=std::clamp(base+rise-foot,0.,rise);
    const double height=rise-notch*available*available/(available+135.);
    // The survey describes folds several kilometres across. Break up
    // long straight crests with rock seams at hiking and driving scale.
    // Include these in both surveys so grade, shadow and collision agree.
    const double rock=glm::smoothstep(1220.,2370.,base+height)*glm::smoothstep(10.,220.,height);
    if (rock<=0.) return height;
    const auto strata=Point(q.x+.34*q.y,q.y-.21*q.x);
    const double striation=noise::gradient(salt+11,strata/Point(110.,52.));
    const double fissure=std::abs(noise::gradient(salt+12,strata/Point(23.,39.)));
    return height+rock*(6.*striation+1.85*(fissure-.24));
}

inline Shape sample(std::uint64_t seed,Point at,double coast,double base,double detail) {
    if (coast<=3200. || glm::dot(at,at)<=240000.*240000.) return {};
    const auto p=rotate(at);
    const auto& survey=Vicinity::around(seed,p);
    const double scale=glm::smoothstep(240000.,635000.,glm::length(p))*glm::smoothstep(3200.,21500.,coast);
    Shape best{};
    for (int i=0;i<survey.count;++i) {
        const auto& c=survey.chains[i];
        const auto d=p-c.centre;
        if (glm::dot(d,d)>=c.length*c.length) continue;
        const Point q{glm::dot(d,c.axis),d.y*c.axis.x-d.x*c.axis.y};
        if (std::abs(q.y)>=c.width*1.35) continue;
        const double warp=noise::gradient(c.salt,q/36000.)*(1.-glm::smoothstep(.68,1.,glm::length(d)/c.length));
        const auto local=Point(q.x,q.y+.35*c.width*warp);
        const double distance=glm::length(local/Point(c.length,c.width));
        if (distance>=1.) continue;
        // A wide, irregular shoulder gives way to folded spurs, with
        // narrow cliffs only where construction has left room for them.
        const double flank=1.-glm::smoothstep(0.,1.,distance);
        const double fold=std::abs(noise::gradient(c.salt+1,local/Point(26300.,10900.)));
        const double rib=std::abs(noise::gradient(c.salt+2,q/Point(9100.,15700.)));
        const double crest=1.-.24*fold-.13*rib;
        double rise=scale*flank*crest*std::max(250.,c.summit-base);
        if (base+rise>750.) rise=alpineRise(c,q,local,base,rise,detail);
        best.merge({rise,c.tundra ? scale*glm::smoothstep(.015,.22,flank) : 0.,0.,flank*scale});
    }

    // Isolated, wooded cones in the lower ranges. The two intersecting
    // ridges make sharp summits without exposing rock faces.
    const auto salt=rng::hash(seed,0xC08E);
    const double grove=noise::gradient(salt,p/28000.);
    if (grove>.22 && base<1045.) {
        const double start=.36+.20*(1.-geography::at(seed,at).hills);
        if (grove<=start) return best;
        const double a=noise::gradient(salt+1,p/3900.);
        const double b=noise::gradient(salt+2,p/5400.);
        const double cone=std::max(0.,1.-1.05*std::hypot(a,b));
        const double pine=scale*glm::smoothstep(start,.72,grove)*cone;
        const double summit=910.+135.*noise::gradient(salt+3,p/17500.);
        const double rise=pine*(summit-base);
        best.merge({rise,0.,pine,0.});
    }
    return best;
}

}

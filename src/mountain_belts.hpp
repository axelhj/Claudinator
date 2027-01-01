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
// chain, whose ends can meet chains in immediately adjoining cells.
inline constexpr double pitch=208000.;
using Point=glm::dvec2;

struct Chain {
    Point centre,axis;
    double length,width,summit;
    std::uint64_t salt;
    bool tundra;

    static Chain draw(std::uint64_t seed,glm::ivec2 cell) {
        const auto key=rng::hash(seed,0xA7BE,cell.x,cell.y);
        Rng random(key);
        const Point middle=(Point(cell)+.5)*pitch;
        const Point at(.6*middle.x-.8*middle.y,.8*middle.x+.6*middle.y);
        if (!random.chance(float(.60*geography::at(seed,at).mountains))) return {};
        const auto kind=random.below(7);
        const double summit=kind==0 ? random.uniform(6400,7950) :
                            kind==6 ? random.uniform(1000,4000) : random.uniform(2050,3980);
        const Point centre=(Point(cell)+Point{random.uniform(.11f,.89f),random.uniform(.11f,.89f)})*pitch;
        const double bearing=random.uniform(0.f,3.141593f);
        return {centre,{std::sin(bearing),std::cos(bearing)},random.uniform(87000,125000),
                random.uniform(39000,64500),summit,key,kind==5};
    }
};

// Repeated samples within a road survey or terrain mesh share the
// neighbourhood. The result depends only on the world seed and cell.
struct Vicinity {
    std::uint64_t seed;
    glm::ivec2 cell;
    std::array<Chain,9> chains;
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
        for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
            const auto c=Chain::draw(seed,cell+glm::ivec2(x,z));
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
        double crest=1.-.24*fold-.13*rib;
        if (detail>0.) {
            const auto ledge=noise::gradient(c.salt+3,local/Point(4520.,1650.));
            const auto spur=noise::gradient(c.salt+4,q/Point(1030.,2510.));
            crest-=detail*(.087*std::abs(ledge)+.053*std::abs(spur));
        }
        const double rise=scale*flank*crest*std::max(250.,c.summit-base);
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

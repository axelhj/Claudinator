#pragma once

#include "noise.hpp"
#include "rng.hpp"
#include "terrain.hpp"
#include "regions.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace terrain::outer {

inline constexpr double kPitch = 128000.0;
inline constexpr double kCore = 115000.0;

inline glm::dvec2 centre(std::uint64_t seed, glm::ivec2 cell) {
    Rng r(rng::hash(seed, 0xA712, cell.x, cell.y));
    const double x = r.uniform(.28f, .72f);
    const double z = r.uniform(.28f, .72f);
    return (glm::dvec2(cell) + glm::dvec2(x, z)) * kPitch;
}

inline double shore(std::uint64_t seed, glm::dvec2 at) {
    if (glm::dot(at, at) < kCore * kCore) return -1e9;
    const auto key = glm::ivec2(glm::floor(at / kPitch));
    double best = -1e9;
    for (int z = -1; z <= 1; ++z)
        for (int x = -1; x <= 1; ++x) {
            const auto cell = key + glm::ivec2(x, z);
            const auto c = centre(seed, cell);
            const auto salt = rng::hash(seed, 0xC0457, cell.x, cell.y);
            const double radius = Rng(salt).uniform(39500.0f, 58500.0f);
            if (glm::length(c) < kCore + radius + 10000.0) continue;
            const auto q = at - c;
            const double distance = glm::length(q);
            const double broad = radius - distance;
            if (broad < std::max(-16000.0, best - 8500.0)) continue;
            const double bays = 5100.0 * noise::fbm(salt, q / 22000.0, 3) +
                                2400.0 * noise::fbm(salt ^ 0x11DE, q / 4800.0, 3);
            best = std::max(best, broad + bays);
        }
    return best;
}

inline double continentalShore(std::uint64_t seed, glm::dvec2 at, glm::dvec2 mainland, glm::dvec2 inland) {
    const glm::dvec2 across(-inland.y, inland.x), delta = at - mainland;
    const glm::dvec2 local(glm::dot(delta, inland), glm::dot(delta, across));
    if (local.x < 8000.0 || local.x > 490000.0 || std::abs(local.y) > 250000.0) return -1e9;

                                                                                     
                                       
    const glm::dvec2 q = local - glm::dvec2(210000.0, 0.0);
    const auto salt = rng::hash(seed, 0xC047);
    double coast = (1.0 - glm::length(q / glm::dvec2(201000.0, 151000.0))) * 151000.0;
    if (coast > -24000.0)
        coast += 18000.0 * noise::fbm(salt, local / 46500.0, 3) + 5800.0 * noise::fbm(salt + 1, local / 16300.0, 3);
    coast = std::min(coast, local.x - 8000.0);
    constexpr std::array<glm::dvec2, 3> islands{{{142000.0, 194000.0}, {266000.0, -192000.0}, {440000.0, 58000.0}}};
    for (std::size_t i = 0; i < islands.size(); ++i) {
        const glm::dvec2 offset = local - islands[i];
        const double radius = Rng(rng::hash(salt, i)).uniform(17000.0f, 27500.0f);
        const double base = radius - glm::length(offset);
        if (base > -12000.0)
            coast = std::max(coast, base + 3300.0 * noise::fbm(rng::hash(salt, i, 1), offset / 8500.0, 3));
    }
    return coast;
}


inline glm::dvec2 chainCentre(std::uint64_t seed, int chain, int k) {
    const double t = k-5.;
    Rng r(rng::hash(seed,0x151B,chain,k));
    const double dx = r.uniform(-31000.f,31000.f);
    const double dz = r.uniform(-148000.f,148000.f);
    if (chain == 0) return {1260000.+t*114000.+dx, 1960000.-8700.*t*t+dz};
    return {-1390000.+t*99000.+dx, -1570000.+9000.*t*t+dz};
}

inline double archipelago(std::uint64_t seed, glm::dvec2 p, int chain) {
    const double step = chain == 0 ? 114000. : 99000.;
    const int nearest = int(std::round((p.x-(chain == 0 ? 1260000. : -1390000.))/step))+5;
    double best = -1.e9;
    for (int k=std::max(0,nearest-1); k<=std::min(10,nearest+1); ++k) {
        const auto d = p-chainCentre(seed,chain,k);
        if (glm::dot(d,d)>110000.*110000.) continue;
        const auto salt = rng::hash(seed,0x151A,chain,k);
        Rng r(salt);
        const double radius = k==5 ? 42000. : r.uniform(13500.f,38000.f);
        const double u = d.x+.28*d.y, v = d.y-.19*d.x;
        const double a = radius - glm::length(glm::dvec2(u, v*r.uniform(.65f,1.3f)));
        const double coast = a + radius*.36*noise::fbm(salt,d/23600.,4) +
                             920.*noise::fbm(salt+1,d/2900.,3);
        best=std::max(best,coast);
    }
    return best;
}

inline double continent(std::uint64_t seed, glm::dvec2 p, int index) {
    const auto salt = rng::hash(seed,0xC04711,index);
    const auto centre = index ? glm::dvec2(-1740000.,135000.) : glm::dvec2(2190000.,0.);
    const auto axis = index ? glm::dvec2(1370000.,1060000.) : glm::dvec2(1850000.,1490000.);
    const auto local = p-centre;
    const auto q = local/axis;


    const auto bay = [&](glm::dvec2 c, glm::dvec2 size, double shear) {
        const auto d = q-c;
        const double u = d.x + d.y*shear;
        return (glm::length(glm::dvec2(u,d.y)/size)-1.) * size.x * axis.y;
    };
    double base = (1.-glm::length(q))*axis.y;
    if (index) {
        base = std::min(base, bay({-.56,.89},{.18,.52},-.43));
        base = std::min(base, bay({.26,-1.},{.24,.39},-.63));
    } else {
        base = std::min(base, bay({-.43,-.93},{.22,.47},-.31));
        base = std::min(base, bay({.45,.95},{.16,.52},-.17));
        base = std::min(base, bay({.83,-.69},{.12,.52},.73));
    }
    if (base < -620000.) return base;
    const double warp = 395000.*noise::fbm(salt,p/685000.,4) + 162000.*noise::fbm(salt+1,p/205000.,3);
    double coast = base + warp;
    if (std::abs(coast) < 51000.)
        coast += (1.-glm::smoothstep(22000.,51000.,std::abs(coast))) *
            (21600.*noise::fbm(salt+2,p/45500.,4) + 3600.*noise::fbm(salt+3,p/6300.,3));
    return coast;
}

// Two distances in the mainland's own frame. The first separates the
// inner and outer islands. The second runs out to sea only on the far
// side, so its mouth meets the main strait without cutting the inner island.
inline glm::dvec2 divides(std::uint64_t seed, glm::dvec2 local) {
    const bool west=local.x<0.;
    const auto salt=rng::hash(seed,0xC04712,west);
    const double u=std::abs(local.x), v=local.y;
    const auto bend=[&](double t,int i) {
        const glm::dvec2 p(t/590000.,1.43+i);
        return 226000.*noise::fbm(salt+i,p,3)+48000.*noise::fbm(salt+2+i,p*4.2,3);
    };
    const double first=u-(west ? 1550000. : 1860000.)+(west ? -.13 : .105)*v-bend(v,0);
    const double second=v-(west ? 175000. : -98000.)+(west ? .22 : -.17)*(u-2140000.)-bend(u,1);
    return {first,second};
}

// Used by the trunk-road planner as well. Never search for an overland
// path to a city on the opposite bank of an open strait.
inline int landmass(std::uint64_t seed,glm::dvec2 local) {
    const auto d=divides(seed,local);
    return (local.x< -120000. ? 3 : 0)+(d.x<0. ? 0 : d.y<0. ? 1 : 2);
}

inline double islandShore(std::uint64_t seed,glm::dvec2 local,double coast) {
    if (coast < -120000. || std::abs(local.x)<850000.) return coast;
    const auto d=divides(seed,local);
    double gap=std::abs(d.x)-53500.;
    if (d.x>0.) gap=std::min(gap,std::abs(d.y)-37200.);
    if (gap<std::min(180000.,coast+49000.)) {
        const auto salt=rng::hash(seed,0xC04713);
        gap+=glm::clamp(34000.*noise::fbm(salt,local/154000.,3)+10800.*noise::fbm(salt+1,local/39600.,3)
             +3700.*noise::fbm(salt+2,local/7300.,3),-27500.,27500.);
        coast=glm::mix(std::min(coast,gap),coast,glm::smoothstep(90000.,150000.,gap));
    }
    return coast;
}

inline double worldShore(std::uint64_t seed, glm::dvec2 p, bool home, glm::dvec2 mainland, glm::dvec2 inland) {
    if (!home) return shore(seed,p);
    const glm::dvec2 across(-inland.y,inland.x), delta=p-mainland;
    const glm::dvec2 local(glm::dot(delta,inland),glm::dot(delta,across));
    double d = continentalShore(seed,p,mainland,inland);

    if (local.x > 242000.) {
        const double x=local.x;
        const double spine=glm::smoothstep(320000.,800000.,x);

        const double reach=glm::clamp(x,310000.,970000.);
        const auto axis=glm::dvec2(reach,-32000.-37000.*spine);
        const double bridge = 50500.+84000.*spine-glm::length(local-axis);
        const double strait=glm::length(local-glm::dvec2(440000.,58000.))-44000.;
        const double channel = x-507000.+51000.*noise::fbm(seed,local/160000.,3)
                               + 224000.*glm::smoothstep(240000.,930000.,std::abs(local.y));
        const double east = std::min(continent(seed,local,0),channel);
        d=std::max(d,std::min(strait,std::max(east,bridge+11500.*noise::fbm(seed,local/39000.,3))));
    } else if (local.x < -87000.) {
        const double channel = -local.x-161000.+65000.*noise::fbm(seed,local/166000.,3);
        d=std::min(continent(seed,local,1),channel);
    }
    if (local.y>1320000.) d=std::max(d,archipelago(seed,local,0));
    if (local.y< -990000.) d=std::max(d,archipelago(seed,local,1));
    return islandShore(seed,local,d);
}

inline glm::dvec2 chartPoint(glm::dvec2 p,bool expand) {
    const double r=glm::length(p);
    constexpr double core=430000.,scale=1.72;
    if (r<=core) return p;
    return p*((core+(r-core)*(expand ? scale : 1./scale))/r);
}

inline double planetShore(std::uint64_t seed,glm::dvec2 at,glm::dvec2 anchor,glm::dvec2 inland) {
    const auto p=chartPoint({glm::dot(at-anchor,inland),glm::dot(at-anchor,glm::dvec2(-inland.y,inland.x))},false);
    const double v=std::abs(p.y);
    // On the inner bay the coastal noise has zero weight. The setback
    // stays below 15 km, so this edge wins against the 55 km cap, the
    // far rim (>=880 km) and the shoulder (>=824 km). This is also
    // inside all straits and islands. Avoid surveying the outer coasts
    // here for every few metres of road and every corner of a plot.
    if (p.x>=0. && p.x<=600000. && v<=60000.) return p.x-(12500.+p.y*p.y/1840000.);
    const auto salt=rng::hash(seed,0xC04713,p.x<0.);
    const double r=glm::length(p);
    if (r>4860000.) return -500000.;
    auto q=p;
    if (r>360000.) {
        const double weight=glm::smoothstep(360000.,1220000.,r);
        const double length=weight*(252000.+250000.*noise::gradient(salt,{.35,.67}));
        q.x+=length*noise::fbm(salt+1,p/974000.,3);
        q.y+=length*noise::fbm(salt+2,p/1380000.,4);
        q.y+=weight*(p.x-(p.x<0 ? -1740000. : 2190000.))*noise::gradient(salt+3,{.47,.38})*.65;
    }
    double d=continent(seed,q,p.x<0 ? 1 : 0);
    if (p.x<0.) d=std::min(d,-p.x-191000.+44000.*noise::fbm(seed,p/166000.,3));
    else if (p.x<1650000.) {
        const double setback=12500.+p.y*p.y/1840000.+glm::smoothstep(60000.,560000.,v)*
            (158000.*noise::fbm(seed+121,p/343000.,4)+16700.*noise::fbm(seed,p/34500.,3));
        const double shoulder=1030000.-v+146000.*noise::fbm(seed+73,p/481000.,3);
        const double bay=std::min({p.x-std::max(7500.,setback),1480000.-p.x,shoulder});
        d=std::max(bay,std::min(d,p.x-55000.));
    }
    if (p.y>1320000.) d=std::max(d,archipelago(seed,p,0));
    if (p.y< -990000.) d=std::max(d,archipelago(seed,p,1));
    return islandShore(seed,p,std::min(d,4710000.-r));
}

// The streamed world has no inset home island, centre plateau or fixed
// coastal capital. Warp two plates in their own frame and divide the far
// plate with straits. Only the coast is stretched, never local relief.
inline double regionalShore(std::uint64_t seed,glm::dvec2 at,glm::dvec2 along) {
    const double r=glm::length(at),edge=town::kChartSpan*.5;
    if (r>edge) return -500000.;
    const auto salt=rng::hash(seed,0xF035);
    const auto side=glm::dvec2(-along.y,along.x);
    glm::dvec2 q(glm::dot(at,along),glm::dot(at,side));
    q.x+=572000.*noise::fbm(salt,glm::dvec2(q.y/1850000.,.39),4);
    const double strait=std::abs(q.x)-72000.+45000.*noise::fbm(salt+1,q/207000.,3);
    const bool west=q.x<0.;
    Rng rng(salt+unsigned(west)+2);
    const double sx=west ? rng.uniform(2.65f,3.35f) : rng.uniform(2.20f,2.52f);
    const double sy=west ? rng.uniform(2.75f,4.55f) : rng.uniform(2.85f,4.00f);
    glm::dvec2 p=q/glm::dvec2(sx,sy);
    p.x+=west ? -367000. : 337000.;
    p.y+=rng.uniform(-355000.f,355000.f)+p.x*rng.uniform(-.18f,.18f);
    double d=continent(seed,p,west);
    if (west) d=islandShore(seed,p,d);
    if (p.y>1320000.) d=std::max(d,archipelago(seed,p,0));
    if (p.y< -990000.) d=std::max(d,archipelago(seed,p,1));
    d=std::min(d*std::min(sx,sy),strait);
    if (r>edge*.78) {
        const double rim=edge*.93-r+617000.*noise::fbm(salt+6,at/815000.,4);
        d=std::min(d,rim);
    }
    if (std::abs(d)<37500.)
        d+=(1.-glm::smoothstep(6000.,37500.,std::abs(d)))*
            (10800.*noise::fbm(salt+7,at/28600.,4)+1750.*noise::fbm(salt+8,at/5100.,3));
    return d;
}

inline double province(std::uint64_t seed, glm::dvec2 p) {
    if (glm::dot(p,p) < 650000.*650000.) return 0.;
    return glm::smoothstep(650000.,900000.,glm::length(p)) *
           noise::fbm(rng::hash(seed,0xA538),p/225000.,3);
}

// A broad base elevation independent of local ridge density. Rotate the
// survey axes so the long divides do not line up with the world grid.
inline double plateLevel(std::uint64_t seed, glm::dvec2 at, double coast, double region) {
    if (coast < 1800. || glm::dot(at,at) <= 165000.*165000.) return 0.;
    const auto salt = rng::hash(seed,0xCE11A);
    const glm::dvec2 p(.8*at.x-.6*at.y,.6*at.x+.8*at.y);
    const double plate = noise::gradient(salt,p/5000000.+glm::dvec2(.31,-.42));
    const double basin = noise::gradient(salt+1,p/1150000.);
    const double shelf = noise::gradient(salt+2,p/50000.);
    const double high = glm::smoothstep(-.06,.36,.38*plate+.36*basin+.25*region+.1*shelf);
    const double inland = glm::smoothstep(1800.,36500.,coast)*glm::smoothstep(165000.,540000.,glm::length(p));
    return inland * high * (470.+105.*basin+43.*shelf);
}

// Survey the long folds before routing. Only the crags and gullies
// above these slopes need to yield to roads, fields and towns.
inline double highlands(std::uint64_t seed,glm::dvec2 at,double coast) {
    if (coast<=3800. || glm::dot(at,at)<=240000.*240000.) return 0.;
    const auto salt=rng::hash(seed,0xA7BE);
    const glm::dvec2 p(.6*at.x+.8*at.y,-.8*at.x+.6*at.y);
    const double belt=glm::smoothstep(.085,.51,noise::gradient(salt,p/glm::dvec2(180000.,78000.)));
    if (belt<=0.) return 0.;
    const double fold=noise::gradient(salt+1,p/glm::dvec2(41500.,26000.));
    const auto uv=glm::dvec2(p.x,p.y+6600.*fold)/glm::dvec2(20500.,7100.);
    const double spine=noise::gradient(rng::hash(salt+2,0),uv);
    const double uplift=noise::gradient(rng::hash(rng::hash(seed,0xA717)+1,0),at/29000.);
    const double mass=880.+375.*uplift+125.*(1.-spine*spine);
    return belt*mass*glm::smoothstep(240000.,635000.,glm::length(p))*glm::smoothstep(3800.,20500.,coast);
}

inline double ranges(std::uint64_t seed, glm::dvec2 at, double upland, double ribs) {
    if (glm::dot(at,at) <= 240000.*240000.) return 0.;
    const auto salt = rng::hash(seed,0xA7BE);
    const glm::dvec2 p(.6*at.x+.8*at.y,-.8*at.x+.6*at.y);
    const double belt = glm::smoothstep(.085,.51,noise::gradient(salt,p/glm::dvec2(180000.,78000.)));
    if (belt <= 0.) return 0.;
    const double fold = noise::gradient(salt+1,p/glm::dvec2(41500.,26000.));
    const auto uv = glm::dvec2(p.x,p.y+6600.*fold)/glm::dvec2(20500.,7100.);
    const double spine = noise::ridged(salt+2,uv,3);
    const double peak = glm::smoothstep(.15,.94,spine);
    const double ridge = (225.+1490.*peak+265.*ribs)*(.42+.75*upland);
    const double rise = belt*ridge*glm::smoothstep(240000.,635000.,glm::length(p));
    if (rise<=820.) return rise;

    // Two crossing folds meet in narrow summits. Leave a broad shoulder
    // above each scarp and fade the whole profile into the foothills.
    const double foldA = noise::gradient(salt+3,p/glm::dvec2(1520.,620.));
    const auto skew = glm::dvec2(p.x+.21*p.y,p.y-.15*p.x);
    const double foldB = noise::gradient(salt+4,skew/glm::dvec2(555.,1770.)+glm::dvec2(.31,-.42));
    const double flank = std::max(std::abs(foldA),.82*std::abs(foldB));
    const double shoulder = 1.-glm::smoothstep(.325,.52,flank);
    const double pinnacle = std::max(0.,1.-3.2*flank);
    return rise + glm::smoothstep(820.,1710.,rise)*(172.*pinnacle+116.*shoulder-85.);
}

inline glm::dvec3 mapElevation(glm::dvec3 c, double height) {
    const auto upland = glm::mix(c,glm::dvec3(.69,.60,.39),.58*glm::smoothstep(175.,630.,height));
    const auto alpine = glm::mix(upland,glm::dvec3(.46,.43,.40),glm::smoothstep(680.,1350.,height));
    return glm::mix(alpine,glm::dvec3(.91,.94,.98),glm::smoothstep(1520.,2280.,height));
}

inline double headland(std::uint64_t seed,glm::dvec2 p,double coast) {
    if (coast<=0. || coast>=4600. || glm::dot(p,p)<190000.*190000.) return 0.;
    const auto salt=rng::hash(seed,0xCEBA);
    const double belt=glm::smoothstep(.06,.38,noise::fbm(salt,p/15800.,3))*
                      glm::smoothstep(190000.,295000.,glm::length(p));
    if (belt<=0.) return 0.;
    const double shoulder=noise::fbm(salt+1,p/1650.,3);
    const double ribs=noise::ridged(salt+2,p/735.,2);
    const double foothill=std::max(40.,176.+135.*shoulder+72.*ribs);
    const double slope=1.-std::exp(-coast/586.);
    return belt*foothill*slope*(1.-glm::smoothstep(1340.,4600.,coast));
}

inline Sample sample(std::uint64_t seed, glm::dvec2 at, double coast, double seabed, double relief,bool regional=false) {
    Sample s;
    s.shore = coast;
    s.weight[0] = 1.0;
    s.height = seabed;
    if (coast > 0.0) {
        const double high = glm::smoothstep(-.22, .45, noise::fbm(rng::hash(seed, 0xA715), at / 21000.0, 3));
        const double rugged = noise::ridged(rng::hash(seed, 0xA716), at / 3600.0, 4);
        const double region = province(seed,at);
        const double plateau = plateLevel(seed,at,coast,region);
        const double height = 13.0 + (100.0 * high + 230.0 * high * high * rugged) * std::exp(1.7 * region);
        s.height = plateau + 9.0 * glm::smoothstep(0.0, 580.0, coast) +
                   height * glm::smoothstep(40.0, 2300.0, coast);
        s.weight = {1.0 - high, high * (1.0 - high), high * high};
        const double foothills=regional ? highlands(seed,at,coast) : 0.;
        s.height+=foothills;
        if (relief > 0.0) {
            const auto salt = rng::hash(seed, 0xA717);
            const double hills = glm::smoothstep(-.6, .6, noise::fbm(salt, at / 4300.0, 3));
            const double upland = glm::smoothstep(-.27, .33, noise::fbm(salt + 1, at / 29000.0, 3));
            const double ridge = noise::ridged(salt + 2, at / glm::dvec2(9200.0, 5400.0), 4);
            const double crest = glm::smoothstep(.42, .90, ridge) * upland * upland;
            const double inland = glm::smoothstep(500.0, 4400.0, coast) * relief;


            const double dry = glm::smoothstep(.05, .52, noise::fbm(salt + 3, at / 43000., 2));
            const double ribs = noise::ridged(salt + 4, at / glm::dvec2(720., 1750.), 2);
            const double cliffs = glm::smoothstep(.28, .69, crest + .09 * (ribs - .5));
            const double gullies = cliffs > 0. ? ravine(salt+5,at) : 0.;
            const double rangesRise = ranges(seed,at,upland,ribs)*glm::smoothstep(3800.,17800.,coast);
            const double peaks = 485. * crest + cliffs * (90. + 160. * std::max(0., ribs - .35) - 48.*gullies);
            const double cape=headland(seed,at,coast)*relief;
            s.height += cape + inland * (std::max(0.,rangesRise-foothills) + 95.0 * hills + peaks * (1. - .48 * dry) * std::exp(1.55 * region));
            // The broad elevation bands can both bottom out at once.
            // Keep shallow rises between them outside the planned plains.
            if (regional && high<.35 && hills<.45 && foothills<225.) {
                const double amount=(1.-glm::smoothstep(.05,.35,high))*(1.-glm::smoothstep(.10,.45,hills))*
                                    (1.-glm::smoothstep(65.,225.,foothills));
                s.height+=inland*amount*(11.+9.*noise::gradient(salt+6,at/1360.)+3.*noise::gradient(salt+7,at/550.));
            }
            const double rock=std::max(glm::smoothstep(12.,165.,cape),
                                       std::max(crest,glm::smoothstep(390.,1350.,rangesRise))*inland);
            s.weight = {s.weight[0] * (1.0 - rock), s.weight[1] * (1.0 - rock),
                        glm::mix(s.weight[2], 1.0, rock)};
        }
    }
    return s;
}

}                             

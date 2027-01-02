#include "terrain.hpp"
#include "noise.hpp"

#include <algorithm>
#include <cmath>

namespace terrain {

void ReliefMask::protect(glm::dvec2 lo, glm::dvec2 hi) {
    const auto first = glm::ivec2(glm::floor(lo / kPitch)), last = glm::ivec2(glm::floor(hi / kPitch));
    for (int z = first.y; z <= last.y; ++z)
        for (int x = first.x; x <= last.x; ++x) protected_.insert(grid::pack(x, z));
}

void ReliefMask::shapeShoulders(std::uint64_t seed) {
    seed_=rng::hash(seed,0xF017);
    constexpr int radius=4;
    for (auto id:protected_) {
        const int x=int(std::uint32_t(id>>32)),z=int(std::uint32_t(id));
        for (int j=-radius;j<=radius;++j) for (int i=-radius;i<=radius;++i) {
            const auto distance=[](int a,int b) {
                const float u=float(std::max({-a,a-1,0})),v=float(std::max({-b,b-1,0}));
                return std::sqrt(u*u+v*v);
            };
            const glm::vec4 d(distance(i,j),distance(i+1,j),distance(i,j+1),distance(i+1,j+1));
            auto& item=slopes_.try_emplace(grid::pack(x+i,z+j),float(radius)).first->second;
            item=glm::min(item,d);
        }
    }
    protected_.clear();
}

double ReliefMask::weight(glm::dvec2 p) const {
    if (!slopes_.empty()) {
        const auto q=p/kPitch;
        const auto cell=glm::ivec2(glm::floor(q));
        const auto it=slopes_.find(grid::pack(cell.x,cell.y));
        if (it==slopes_.end()) return 1.;
        const auto t=glm::fract(q);
        const auto h=glm::dvec4(it->second);
        const double d=glm::mix(glm::mix(h.x,h.y,t.x),glm::mix(h.z,h.w,t.x),t.y);
        if (d<=0. || d>=4.) return d<=0. ? 0. : 1.;
        const auto width=3.+noise::gradient(seed_,q/4.);
        return glm::smoothstep(0.,width,d);
    }
    if (protected_.empty()) return 0.0;
    const glm::ivec2 centre(glm::floor(p / kPitch));
    if (protected_.contains(grid::pack(centre.x, centre.y))) return 0.0;
    double distance2 = kPitch * kPitch;
    for (int z = -1; z <= 1; ++z)
        for (int x = -1; x <= 1; ++x) {
            if (x == 0 && z == 0) continue;
            const auto cell = centre + glm::ivec2(x, z);
            if (!protected_.contains(grid::pack(cell.x, cell.y))) continue;
            const auto mid = (glm::dvec2(cell) + 0.5) * kPitch;
            const auto d = glm::max(glm::abs(p - mid) - kPitch * 0.5, 0.0);
            distance2 = std::min(distance2, glm::dot(d, d));
        }
    return glm::smoothstep(0.0, kPitch * kPitch, distance2);
}

double ravine(std::uint64_t seed, glm::dvec2 local) {
    const double warp = 91.*noise::gradient(seed,local/glm::dvec2(850.,710.));
    const auto uv = glm::dvec2((local.x+warp)/330.,local.y/1560.);
    const double trunk = noise::gradient(seed+1,uv);
    const double branch = noise::gradient(seed+2,uv*glm::dvec2(2.4,1.7));
    const double d = std::min(std::abs(trunk),.08+std::abs(trunk+.34*branch));
    return 1.-glm::smoothstep(.0,.32,d);
}

double ridgeHeight(std::uint64_t seed, glm::dvec2 p, glm::dvec2 a, glm::dvec2 b,
                          double width, double scale) {
    const glm::dvec2 axis = b - a;
    const double length = glm::length(axis);
    const glm::dvec2 along = axis / length, across(-along.y, along.x);
    const glm::dvec2 local(glm::dot(p - a, along), glm::dot(p - a, across));
    const double t = glm::clamp(local.x / length, 0.0, 1.0);
    const double taper = glm::smoothstep(0.0, 0.26, t) * glm::smoothstep(0.0, 0.26, 1.0 - t);
    const double foothill = noise::fbm(rng::hash(seed, 0xA552), p / 2450.0, 3);
    if (taper <= 0.0) return 52.0 + 29.0 * foothill;
    const double offset = 0.38 * width * taper * std::sin(5.1 * t + a.x / 3900.0);
    const double slow = noise::fbm(rng::hash(seed, 0xA553), p / 2600.0, 2);
    const double d = (local.y - offset - 170.0 * slow) / width;
    const double flank = glm::mix(0.78, 1.45, glm::smoothstep(-0.25, 0.25, d));
    const double shoulder = d / flank;
    const double crest = std::exp(-shoulder * shoulder) * taper;
    if (crest <= 0.002) return 52.0 + 29.0 * foothill;
    const double aSaddle = (t - 0.38) / 0.075, bSaddle = (t - 0.73) / 0.09;
    const double saddle = 1.0 - 0.40 * std::exp(-aSaddle * aSaddle) - 0.32 * std::exp(-bSaddle * bSaddle);
    const double ribs = noise::ridged(rng::hash(seed, 0xA554), glm::dvec2(local.x / 690.0, local.y / 2400.0), 3);

    const double bed = crest + .036 * (ribs - .55) + .05 * slow;
    const double scarp = glm::smoothstep(.36, .59, bed) * (1. - glm::smoothstep(.63, .92, bed));
    const double top = 470. + 120. * slow + 105. * ribs + 115. * scarp + 64. * std::max(0., ribs - .63);
    const double cut = 53. * ravine(seed+0xA555,local) * (1.-glm::smoothstep(.65,.97,crest));
    return 52.0 + 29.0 * foothill + glm::smoothstep(0.002, 0.018, crest) * crest * saddle * scale * (top-cut);
}

namespace desert {

double slipFace(double phase) {
    const double cycle=phase-std::floor(phase);
    const double u=cycle<.73 ? cycle/.73 : (1.-cycle)/.27;
    return u*u*(2.-u)+.14*u*u*(1.-u);
}

double relief(std::uint64_t seed,glm::dvec2 p,double shore,double height,double mask) {
    if (mask<=0. || shore<5. || height>=920.) return 0.;
    const auto salt=rng::hash(seed,0xDE57);
    const glm::dvec2 q{.8*p.x+.6*p.y,.8*p.y-.6*p.x};
    const double fetch=glm::smoothstep(-.4,.33,noise::gradient(salt,p/4100.));
    const double wind=noise::gradient(salt+1,q/glm::dvec2(1710.,1090.));
    const double bend=noise::gradient(salt+2,q/glm::dvec2(610.,318.));
    const double phase=(q.x+174.*wind+48.*bend)/288.;
    const double crescent=noise::gradient(salt+3,q/glm::dvec2(348.,150.));
    const double crest=slipFace(phase);
    const double spur=slipFace(2.07*phase+.20*crescent+.00024*q.y);
    const double sand=crest*(23.+10.*wind+5.*bend)+spur*(3.8+1.6*crescent);
    const double amount=.23+.77*fetch;
    const double coast=glm::smoothstep(5.,235.,shore);
    return mask*coast*(1.-glm::smoothstep(350.,920.,height))*amount*sand;
}

glm::dvec3 mapTint(double height,double slope) {
    const double rock=glm::max(glm::smoothstep(130.,860.,height),glm::smoothstep(.19,.62,slope));
    return glm::mix(glm::dvec3(.94,.77,.48),glm::dvec3(.56,.36,.25),rock);
}

}

double Islet::exposure(glm::dvec2 p) const {
    if (!cliffs()) return 0.;
    const auto d = p - centre;
    return glm::smoothstep(.08, .58, glm::dot(d, windward()) / half.y +
                           .13 * std::sin(glm::dot(d, axis) * .057 + phase));
}

double Islet::shore(glm::dvec2 p) const {
    const auto d = p-centre;
    const glm::dvec2 q(glm::dot(d,axis), d.y*axis.x-d.x*axis.y);
    if (chain) {
        // A rounded, tapering spine with coves on alternating sides. Keep
        // the ends smooth and a dry core even for the smallest skerries.
        const double t = q.x/half.x;
        const double v = q.y/half.y - .22*std::sin(3.9*t+phase);
        const double scallop = .14*std::sin(6.*t-phase)+.09*std::sin(10.*v+phase);
        const double coast = (1.-std::sqrt(t*t+v*v)+scallop)*half.y;
        return std::min(coast, radius()-glm::length(q));
    }
    const double radius = std::min(half.x,half.y)*.64;
    const auto wall = glm::abs(q)-half+radius;
    const double coast = radius-glm::length(glm::max(wall,0.))-std::min(0.,std::max(wall.x,wall.y));
    if (coast < -95.) return coast;
    const double lobe = std::sin(.041*q.x+.023*q.y+phase)+std::cos(.019*q.x-.062*q.y-phase);
    const double detail=6.*lobe+2.7*std::sin(.113*q.x+.087*q.y+phase);
    return coast+detail*glm::smoothstep(-95.,-72.,coast);
}

void IsletGroup::add(Islet island) {
    const double r = island.radius()+100.;
    lo = glm::min(lo,island.centre-r);
    hi = glm::max(hi,island.centre+r);
    const auto first=grid::cellAt(island.centre.x-r,island.centre.y-r);
    const auto last=grid::cellAt(island.centre.x+r,island.centre.y+r);
    for (int z=first.z; z<=last.z; ++z) for (int x=first.x; x<=last.x; ++x)
        byCell[grid::pack(x,z)].push_back(std::uint32_t(islands.size()));
    islands.push_back(island);
}

double IsletGroup::shore(glm::dvec2 p) const {
    double d = -1e9;
    for (const auto i : nearby(p)) d = std::max(d,islands[i].shore(p));
    return d;
}

void IsletGroup::shape(glm::dvec2 p, Sample& base) const {
    for (const auto i : nearby(p)) {
        const auto& island=islands[i];
        const double coast = island.shore(p);
        if (coast <= -84.) continue;
        double h = coast >= 0. ? island.height*glm::smoothstep(0.,21.,coast) : coast*.31;
        if (island.chain && coast>=0.) {
            const auto q=p-island.centre;
            const double knolls=.83+.11*std::sin(q.x*.05+island.phase)+.06*std::sin(q.y*.077);
            h=std::min(island.height,3.8)*glm::smoothstep(0.,18.,coast)
                +std::max(0.,island.height-3.8)*knolls*glm::smoothstep(18.,island.half.y,coast);
        }
        const double wall = island.exposure(p);
        if (wall > 0.) {
            const double along = glm::dot(p-island.centre, island.axis);
            const double rim = 6.2 + 1.65 * std::sin(along*.11 + island.phase);
            const double ridge = .85 + .15 * std::sin(along*.058 - island.phase);
            const double lift = std::min(36., island.half.y * .48) * ridge;
            h += wall * (lift * glm::smoothstep(0., rim, coast)
                       - 7. * glm::smoothstep(0., 8., -coast));
        }
        base.shore = std::max(base.shore,coast);
        base.height = glm::mix(base.height,std::max(base.height,h),glm::smoothstep(-84.,-40.,coast));
        if (coast >= 0.) base.weight = {1.-wall,0.,wall};
    }
}

Sample Island::sample(glm::dvec2 xz) const {
    auto base=sampleBase(xz);
    if (islets_.near(xz)) islets_.shape(xz,base);
    if (desert_ && base.height>0.)
        base.height+=desert::relief(seed_,xz,base.shore,base.height,reliefMask_.weight(xz));
    return base;
}

}

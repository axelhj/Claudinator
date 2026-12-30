#pragma once

// Included inside viaduct.cpp. Keep the whole traffic opening free. The
// cable-stayed river bridges put piers under the outer part of each ramp,
// starting at 22% of its length (see highway.cpp). Choose an
// existing pavement section on the landward side of that line.
glm::dvec2 roadOpening(const town::Viaduct& v,const std::vector<Station>& stations) {
    if (!v.river || v.pylons.empty()) return {v.a0,v.a1};
    glm::dvec2 opening(v.s0,v.s1);
    for (const auto& q:stations) {
        if (q.s<=v.s0+.22*v.ramp) opening.x=std::max(opening.x,q.s);
        if (q.s>=v.s1-.22*v.ramp) opening.y=std::min(opening.y,q.s);
    }
    return opening;
}

// Limit the width on the inside of a turn. In the direction of the
// pavement edge, even two maximal adjacent slopes may use at most 85%
// of its length. This prevents a bow tie at a tight bend or snapped node.
void slopeLimits(std::vector<Station>& stations,double halfWidth) {
    for (std::size_t i=1;i<stations.size();++i) {
        auto& a=stations[i-1];
        auto& b=stations[i];
        if (glm::dot(a.n,b.n)>.999999*glm::length(a.n)*glm::length(b.n)) continue;
        for (int k=0;k<2;++k) {
            const double side=k ? 1. : -1.;
            const auto d=b.c-a.c+(b.n-a.n)*(side*halfWidth);
            const auto in=std::max(0.,glm::dot(d,glm::normalize(a.n)*side))+
                          std::max(0.,glm::dot(d,glm::normalize(b.n)*-side));
            if (in<1.e-9) continue;
            const double limit=.85*glm::dot(d,d)/in;
            a.room[k]=std::min(a.room[k],limit);
            b.room[k]=std::min(b.room[k],limit);
        }
    }
}

struct RampSide {
    glm::vec3 deck,lip,shoulder,toe,base;
    bool retained;
};

RampSide rampSide(const Builder& b,const Station& q,int k,bool abutment,FillClearance& space) {
    const auto& road=b.plan.roads().roads[b.v.road];
    const double side=k ? 1. : -1.;
    const auto dir=glm::normalize(q.n)*side;
    const auto p=q.c+q.n*(b.halfWidth*side);
    const double deck=b.top(q,b.halfWidth*side);
    // The distant pavement floats up a little against coarser ground.
    // Absorb this in the coping, keeping all earthworks identical at a
    // mixed-detail seam. At a span the lip meets the soffit exactly.
    const double level=deck-b.liftAtLod();
    const double land=b.plan.island().ground(p),drop=level-land;
    const double lip=level-(abutment ? b.endDepth() : .28);
    const auto edge=b.local(p,lip);
    const auto base=b.local(p,std::min(lip,land)-1.6);
    RampSide s{b.local(p,deck),edge,edge,edge,base,true};
    if (q.s<=b.v.s0+1.e-6 || q.s>=b.v.s1-1.e-6 || drop<.46 || drop>14.) return s;

    // Roll the toe inward on the last few courses of fill. The wing
    // wall meets a compact shoulder rather than the full-width bank.
    const double approach=std::min(std::abs(q.s-b.v.a0),std::abs(q.s-b.v.a1));
    const double slope=b.city ? glm::mix(.99,1.6,glm::smoothstep(0.,24.,approach)) : 1.6;
    const double run=std::min(q.room[k],1.15+slope*drop);
    if (run<std::max(1.5,drop)) return s;
    const auto toe=p+dir*run;
    const auto floor=b.plan.island().ground(toe);
    if (floor>lip-.08 || lip-floor>run+1. || !space.allows(p,toe,&road,nullptr)) return s;
    const double stone=std::min(1.03,run*.28);
    // Keep the crown above the direct chord to the toe. Even uphill,
    // a triangle fan from the lip then stays inside the wing wall.
    const double fall=std::min(.21,.6*stone*(lip-floor+.51)/run);
    s.shoulder=b.local(p+dir*stone,lip-fall);
    s.toe=b.local(toe,floor-.51);
    s.base=b.local(toe,std::min(double(base.y),floor-1.6));
    s.retained=false;
    return s;
}

struct RampSample {
    std::array<RampSide,2> edge;
    double arc=-1.;
};

void roadRamp(Builder& b,const Station& a,const Station& e,glm::dvec2 opening,
              FillClearance& space,RampSample& last) {
    const bool start=std::abs(a.s-opening.y)<1.e-6,end=std::abs(e.s-opening.x)<1.e-6;
    const auto across=glm::normalize(a.n+e.n);
    const Surface stone{Material::Rock,b.plan.island().desert() ?
        glm::vec3(.69f,.54f,.37f) : glm::vec3(.51f,.465f,.389f)};
    const Surface subsoil{Material::Rock,{.44f,.37f,.29f}};
    // A slope may disappear entirely where it meets a retaining wall.
    // Wind the remaining triangle from its own area, even if its sibling
    // in the strip has zero area at that end.
    const auto triangle=[&](glm::vec3 x,glm::vec3 y,glm::vec3 z,glm::vec3 out) {
        if (glm::dot(glm::cross(y-x,z-x),out)<0.f) std::swap(y,z);
        const auto uv=[&](glm::vec3 p) {
            if (b.m.surface.material==Material::Ground) return glm::vec2(0);
            if (out.y>.3f) return glm::vec2(p.x,p.z);
            return glm::vec2(std::abs(out.x)>std::abs(out.z) ? p.z : p.x,p.y);
        };
        b.m.tri(x,y,z,uv(x),uv(y),uv(z));
    };
    const auto sample=[&](const Station& q,bool wall) {
        if (last.arc!=q.s) {
            last.arc=q.s;
            auto& ends=last.edge;
            ends[0]=rampSide(b,q,0,wall,space);
            ends[1]=rampSide(b,q,1,wall,space);
            const auto floor=std::min(ends[0].base.y,ends[1].base.y);
            ends[0].base.y=ends[1].base.y=floor;
        }
        return last.edge;
    };
    const auto left=sample(a,start),right=sample(e,end);
    for (int k=0;k<2;++k) {
        const auto& p=left[k];
        const auto& q=right[k];
        const auto n=Builder::flat(across*(k ? 1. : -1.));
        const auto strip=[&](Surface material,glm::vec3 x,glm::vec3 y,glm::vec3 z,glm::vec3 w,glm::vec3 out) {
            b.m.surface=material;
            triangle(x,y,z,out);
            triangle(x,z,w,out);
        };
        const glm::vec3 up(0,1,0);
        strip(kWall,p.deck,q.deck,q.lip,p.lip,n);
        strip(stone,p.lip,q.lip,q.shoulder,p.shoulder,up);
        strip(roadparts::kBankSurface,p.shoulder,q.shoulder,q.toe,p.toe,up);
        strip(p.retained || q.retained ? kWall : subsoil,p.toe,q.toe,q.base,p.base,n);
    }
    // Seal the base even on the coarse, steeply triangulated terrain.
    b.m.surface=kSoffit;
    b.quad(left[0].base,right[0].base,right[1].base,left[1].base,{0,-1,0});
    const auto close=[&](const std::array<RampSide,2>& r,glm::dvec2 dir) {
        const auto out=Builder::flat(dir);
        b.m.surface=kWall;
        b.quad(r[0].base,r[1].base,r[1].lip,r[0].lip,out);
        for (const auto& wing:r) if (!wing.retained) {
            triangle(wing.lip,wing.shoulder,wing.toe,out);
            triangle(wing.lip,wing.toe,wing.base,out);
            if (!b.city || b.lod) continue;
            const auto span=wing.toe-wing.shoulder;
            const auto steps=int(glm::length(span)/2.7f);
            const auto width=glm::vec3(out.z,0,-out.x);
            b.m.surface={Material::Concrete,{.46f,.47f,.46f}};
            for (int j=1;j<steps;++j) {
                const auto top=wing.shoulder+span*(float(j)/steps)+out*.024f;
                const auto low=glm::vec3(top.x,wing.toe.y-.18f,top.z);
                if (top.y>low.y+.2f) b.m.beam(low,top,width*.046f,out*.018f);
            }
            b.m.surface=kWall;
        }
        abutmentDetail(b.m,{r[0].lip,r[0].shoulder,r[0].toe},
                       {r[1].lip,r[1].shoulder,r[1].toe},out,b.lod,b.city);
    };
    if (start) close(left,-a.along());
    if (end) close(right,e.along());
}

#pragma once

#include "gen/local_abutment.hpp"

// Included inside railway.cpp so both services use the same local origin,
// winding order, track materials and physical ticket machines.
void localSegment(const Ctx& c,FillClearance& space,PreviousBank& last,const town::LocalLine& line,std::size_t i) {
    const auto& r=c.rail;
    const auto j=r.next(i);
    const bool crossing=line.crossing[i];
    constexpr double edge=kLocalHalf;
    c.m.surface=crossing ? kDeck : kBallast;
    const auto deck=[&](std::size_t k) {
        const auto prev=(k+r.pts.size()-1)%r.pts.size();
        return line.crossing[prev] || line.crossing[k] ? .122 : -.126;
    };
    const auto deckA=deck(i),deckB=deck(j);
    face(c.m,c.at(i,-edge,deckA),c.at(j,-edge,deckB),c.at(j,edge,deckB),c.at(i,edge,deckA),{0,1,0});
    if (!r.bridge[i]) {
        localFormation(c,space,last,i,j,deckA,deckB,crossing);
    } else {
        c.m.surface=kDeck;
        strip(c,i,j,{-edge,kLocalSoffit},{edge,kLocalSoffit},{0.,-1.});
        for (const double side:{-1.,1.}) {
            c.m.surface=kDeck;
            const auto n=glm::vec2(c.normal(i)*side);
            face(c.m,c.at(i,side*edge,deckA),c.at(j,side*edge,deckB),
                 c.at(j,side*edge,kLocalSoffit),c.at(i,side*edge,kLocalSoffit),{n.x,0.f,n.y});
            c.m.surface=kMast;
            strip(c,i,j,{side*2.15,.84},{side*2.15,.94},{side,0.});
            if (c.lod==0) for (int k=0;k<5;++k) {
                const float f=k*.2f;
                boxAt(c,i,{float(side*2.15),.41f+(r.height[j]-r.height[i])*f,float(f*r.step)},
                      {.04f,.56f,.04f});
            }
        }
        if (r.bridge[i]==1 && i%2==0 && r.bridge[(i+r.pts.size()-1)%r.pts.size()]==1) {
            const float bottom=float(c.groundAt(i,0.)-r.height[i])-1.9f;
            c.m.surface=kPier;
            if (bottom<-1.4f) boxAt(c,i,{0,(bottom-1.14f)*.5f,0},{1.6f,(-1.14f-bottom)*.5f,.85f});
        }
    }
    if (c.collide || c.lod>=2) return;
    c.m.surface=kRail;
    for (double side:{-1.,1.}) {
        const double x=side*(kRailGauge*.5+.035);
        strip(c,i,j,{x-.035,kRailTop},{x+.035,kRailTop},{0,1});
        for (double k:{-1.,1.})
            strip(c,i,j,{x+k*.035,.0},{x+k*.035,kRailTop},{k,0});
        if (crossing) {
            c.m.surface=kDark;
            strip(c,i,j,{x-side*.094,.126},{x-side*.036,.126},{0,1});
            c.m.surface=kRail;
        }
    }
    if (crossing || c.lod!=0) return;
    c.m.surface={Material::TrimPaint,{.32f,.25f,.19f}};
    const auto count=std::max(1,int(r.step/.65));
    for (int k=0;k<count;++k) {
        const float u=(k+.5f)/count;
        if (glm::mix(deckA,deckB,double(u))>-.01) continue;
        boxAt(c,i,{0,-.091f+(r.height[j]-r.height[i])*u,float(r.step*u)},
              {1.24f,.091f,.107f},kAllFaces&~kBottom);
    }
}

// A striped St Andrew's cross on both approaches, outside the carriageway.
void crossbucks(const Ctx& c,const town::LevelCrossing& road) {
    const auto p=road.centre-c.origin;
    const auto right=glm::dvec2(-road.along.y,road.along.x);
    constexpr Surface red{Material::TrimPaint,{.83f,.045f,.021f}};
    constexpr Surface white{Material::TrimPaint,{.97f,.945f,.84f}};
    for (int k:{-1,1}) {
        const auto base=p+(road.along*8.-right*(road.halfWidth+1.15))*double(k);
        const auto at=[&](float x,float y,float z) {
            const auto v=base+right*double(k*x)+road.along*double(k*z);
            return glm::vec3(v.x,road.height+y,v.y);
        };
        c.m.surface=kMast;
        c.m.box(at(0,.82f,0),{.057f,1.96f,.057f});
        if (c.collide) continue;
        for (int sign:{-1,1}) {
            const float z=sign<0 ? .094f : .158f;
            const auto a=at(-.63f,2.52f-sign*.46f,z);
            const auto b=at(.63f,2.52f+sign*.46f,z);
            const auto along=glm::normalize(b-a);
            const auto depth=at(0,0,.052f)-at(0,0,0);
            const auto up=glm::normalize(glm::cross(along,depth))*.172f;
            for (int i=0;i<3;++i) {
                c.m.surface=i==1 ? white : red;
                const auto p0=glm::mix(a,b,i==0 ? 0.f : i==1 ? .21f : .79f);
                const auto p1=glm::mix(a,b,i==0 ? .21f : i==1 ? .79f : 1.f);
                c.m.beam(p0-up*.5f,p1-up*.5f,up,depth);
            }
        }
        c.m.surface=white;
        c.m.box(at(0,1.21f,0),{.066f,.49f,.066f});
        c.m.surface=red;
        for (float y:{.83f,1.21f,1.59f}) c.m.box(at(0,y,0),{.072f,.095f,.072f});
    }
}

void localPlatform(const Ctx& c,FillClearance& space,const town::LocalStation& st,std::size_t i) {
    const auto& r=c.rail;
    const float sign=glm::dot(st.platform.right,r.normalAt(i))>0. ? 1.f : -1.f;
    const auto box=[&](Surface s,float x,float y,float z,float w,float h,float d) {
        c.m.surface=s;
        boxAt(c,i,{x*sign,y,z},{w,h,d});
    };
    constexpr float top=town::kPlatformUp;
    constexpr Surface blue{Material::TrimPaint,{.065f,.23f,.33f}};
    constexpr Surface ivory{Material::TrimPaint,{.93f,.88f,.76f}};
    constexpr Surface wood{Material::TrimPaint,{.48f,.265f,.152f}};
    box(kPlatformTop,3.8f,top-.182f,0,2.17f,.182f,36.f);
    box(kPlatformEdge,3.8f,-.21f,0,2.11f,.594f,35.9f);
    if (!c.collide) box(kYellow,2.05f,top+.006f,0,.103f,.006f,35.98f);
    for (int z=-33;z<=33;z+=6) {
        const auto support=r.pts[i]+r.dir(st.s)*double(z)+st.platform.right*4.;
        const double base=c.plan.island().ground(support)-r.height[i];
        if (base<-.7) box(kPier,4.f,float(base*.5-.85),float(z),1.2f,float(.1-base*.5),.44f);
    }
    const float shelter=st.interchange ? 17.f : 5.2f;
    box(blue,4.,top+3.1f,0,2.57f,.115f,shelter);
    box(ivory,4.,top+3.26f,0,2.58f,.05f,shelter+.035f);
    for (float side:{-1.f,1.f}) {
        for (int k=0;k<(st.interchange ? 3 : 1);++k)
            box(blue,5.1f,top+1.5f,side*(shelter-.32f-5.f*k),.088f,1.5f,.082f);
        box(wood,4.87f,top+.52f,side*2.93f,.32f,.06f,1.32f);
        box(wood,5.14f,top+.8f,side*2.93f,.06f,.23f,1.32f);
        for (float dz:{-1.f,1.f}) box(kMast,4.88f,top+.24f,side*2.93f+dz,.12f,.24f,.08f);
        box(blue,5.15f,top+1.62f,side*21.7f,.06f,1.62f,.06f);
        box(blue,5.15f,top+2.7f,side*21.7f,.139f,.393f,1.45f);
        if (!c.collide && c.lod==0) {
            // The blue platform boards repeat the line and stop numbers
            // from the ticket machine. Read from the near side of the track.
            const auto digits=[&](int n,float x,Surface ink) {
                constexpr int mask[]{0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
                for (;n>0;n/=10,x-=.36f) {
                    const auto stripe=[&](int bit,float dx,float dy,float w,float h) {
                        if (mask[n%10]&(1<<bit))
                            box(ink,5.f,top+2.7f+dy,side*21.7f-sign*(x+dx),.014f,h,w);
                    };
                    stripe(0,0,.24f,.13f,.021f);
                    stripe(1,.119f,.12f,.021f,.103f);
                    stripe(2,.119f,-.12f,.021f,.103f);
                    stripe(3,0,-.24f,.13f,.021f);
                    stripe(4,-.119f,-.12f,.021f,.103f);
                    stripe(5,-.119f,.12f,.021f,.103f);
                    stripe(6,0,0,.13f,.021f);
                }
            };
            const auto& stations=c.plan.localRail().stations;
            digits(st.line+1,-.38f,kYellow);
            digits(int(&st-stations.data())+1,1.08f,ivory);
            box({Material::Lamp,{1.f,.9f,.7f}},3.81f,top+2.95f,side*2.7f,.11f,.032f,1.08f);
        }
    }
    station::shelter([&](Surface s,float x,float y,float z,float w,float h,float d) {
        box(s,x,top+y,z,w,h,d);
    },shelter,st.interchange,st.line,c.lod,c.collide);
    if (!c.collide && c.lod==0) {
        const auto d=r.dir(st.s);
        station::clock(c.m,c.at(i,3.61*sign,top+2.536),{float(d.x),0,float(d.y)});
    }
    if (c.lod<2) ticketMachine(c,st.platform);
    // A real, walkable link at the quiet end of the canopy. Interchanges
    // use the facing high-speed platform, clear of the station building.
    const auto along=r.dir(st.s);
    const auto side=st.platform.right;
    const auto p=r.at(st.s)+along*27.;
    const auto from=p+side*5.94;
    auto to=p+side*20.;
    double end=c.plan.island().ground(to)-.12;
    if (st.interchange) {
        const auto& express=c.plan.railway();
        const auto& main=express.stations[st.express];
        const double s=main.s+(glm::dot(along,express.dir(main.s))>0 ? 27. : -27.);
        to=express.at(s)-side*(town::kPlatformOut-.1);
        end=express.heightAt(s)+top-.005;
    }
    const double start=top+double(r.height[i])-.004;
    auto edge=from;
    auto across=along;
    if (!st.interchange && std::abs(end-start)>8.) {
        // At elevated stops turn the ramp lengthwise along the platform.
        // Keep a flat landing before the descent and stay inside the
        // gap to any parallel express tracks.
        box(kDeck,8.48f,top-.15f,27.f,2.52f,.146f,1.5f);
        across=side;
        edge=p+side*9.5-along*1.5;
        for (double run=18.;run<=60.;run+=6.) {
            to=edge-along*run;
            end=c.plan.island().ground(to)-.12;
            if (std::abs(end-start)<run*.56) break;
        }
    }
    const auto pos=[&](glm::dvec2 x,double h,float offset) {
        const auto d=x-c.origin+across*double(offset);
        return glm::vec3(d.x,h,d.y);
    };
    // A solid slab keeps the soffit and both end faces visible from
    // below an elevated stop. Preserve the walking surface at each end.
    c.m.surface=kDeck;
    const auto width=glm::vec3(across.x,0.,across.y);
    c.m.beam(pos(edge,start-.28,-1.5f),pos(to,end-.28,-1.5f),width*3.f,{0,.28f,0});
    const auto run=glm::distance(edge,to);
    if (!st.interchange && run>=17.) {
        const auto axis=(to-edge)/run;
        const auto depth=glm::vec3(axis.x,0.,axis.y)*.32f;
        const int spans=int(std::ceil(run/10.));
        for (int k=0;k<spans;++k) {
            const double t=std::max(.4/run,double(k)/spans);
            const auto at=glm::mix(edge,to,t);
            const double foot=c.plan.island().ground(at)-.5;
            const double y=glm::mix(start,end,t)-.15;
            if (foot>=y-.9 || !space.allows(at-across,at+across,nullptr,&r)) continue;
            c.m.surface=kPier;
            c.m.beam(pos(at,foot,-.56f)-depth*.5f,pos(at,y,-.56f)-depth*.5f,width*1.12f,depth);
        }
    }
    if (c.collide || c.lod>0) return;
    for (float s:{-1.f,1.f}) {
        const auto a=pos(edge,start,s*1.5f),b=pos(to,end,s*1.5f);
        const auto out=width*s;
        c.m.surface=kMast;
        for (int j=0;j<=7;++j)
            c.m.box(glm::mix(a,b,j/7.f)+glm::vec3(0,.43f,0),{.038f,.5f,.038f});
        c.m.beam(a+glm::vec3(0,.9f,0),b+glm::vec3(0,.9f,0),out*.06f,{0,.07f,0});
    }
}

void localRailway(std::vector<Vertex>& out,const town::Plan& plan,grid::CellCoord cell,int lod,bool collide) {
    const auto& net=plan.localRail();
    MeshBuilder m(out);
    FillClearance space(plan,cell);
    for (const auto id:net.in(cell)) {
        const auto& line=net.lines[id];
        const auto& r=line.route;
        const Ctx c{plan,r,grid::cellOrigin(cell),m,lod,collide};
        PreviousBank last;
        for (const auto i:r.segmentsIn(cell)) {
            const auto p=r.pts[i];
            if (grid::cellAt(p.x,p.y)==cell) localSegment(c,space,last,line,i);
        }
        for (std::size_t k=0;k<r.stations.size();++k) {
            const auto i=std::size_t(std::lround(r.stations[k].s/r.step));
            const auto p=r.pts[i];
            if (grid::cellAt(p.x,p.y)==cell) localPlatform(c,space,net.stations[line.firstStation+k],i);
        }
        if (lod<2) for (const auto& road:line.signs)
            if (grid::cellAt(road.centre.x,road.centre.y)==cell) crossbucks(c,road);
    }
}

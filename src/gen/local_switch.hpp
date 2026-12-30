#pragma once

// The through rails and the line taken by stopping trains share sleepers
// between the blades and crossing nose. All lateral dimensions come from
// LocalLine::mainOffset, including on the neighbouring bridge spans.
void throughRails(const Ctx& c,std::size_t i,std::size_t j,double a,double b) {
    if (std::abs(a)+std::abs(b)<.001) return;
    const auto normal=glm::vec2(c.normal(i));
    const auto rail=[&](double x,double y,double half,float up) {
        face(c.m,c.at(i,x-half,up),c.at(j,y-half,up),c.at(j,y+half,up),c.at(i,x+half,up),{0,1,0});
        for (double side:{-1.,1.}) {
            const double u=x+side*half,v=y+side*half;
            face(c.m,c.at(i,u,0),c.at(j,v,0),c.at(j,v,up),c.at(i,u,up),
                 {float(normal.x*side),0,float(normal.y*side)});
        }
    };
    c.m.surface=kRail;
    const double sign=(a+b)>0.?1.:-1.;
    const double x=sign*(kRailGauge*.5+.035);
    // Keep a small height separation at the steel frog to avoid two
    // coplanar top faces fighting as the points diverge.
    for (double side:{-1.,1.}) rail(a+side*x,b+side*x,.035,kRailTop+.0025f);
    if (c.lod>0) return;
    if (std::min(std::abs(a),std::abs(b))<1.6 && std::max(std::abs(a),std::abs(b))>=1.6) {
        rail(-x+.124*sign,-x+.124*sign,.026,.145f);
        rail(a+x-.124*sign,b+x-.124*sign,.026,.145f);
    }
    const auto motor=[&](double u) {
        const auto z=float(c.rail.step*u);
        const auto y=float((c.rail.height[j]-c.rail.height[i])*u);
        c.m.surface=kMast;
        boxAt(c,i,{float(-1.43*sign),y+.025f,z},{.53f,.055f,.062f});
        c.m.surface=kDark;
        boxAt(c,i,{float(-1.75*sign),y+.14f,z},{.26f,.13f,.495f});
        c.m.surface=kYellow;
        boxAt(c,i,{float(-1.75*sign),y+.29f,z},{.225f,.023f,.44f});
    };
    if (std::abs(a)<.001 && std::abs(b)>=.001) motor(.6);
    if (std::abs(b)<.001 && std::abs(a)>=.001) motor(.4);
}

void localSpan(const Ctx& c,const town::LocalLine& line,std::size_t i,std::size_t j,double deckA,double deckB) {
    const auto& r=c.rail;
    c.m.surface=kDeck;
    const auto left=localEdge(line,i,-1.),right=localEdge(line,i,1.);
    face(c.m,c.at(i,left,kLocalSoffit),c.at(j,localEdge(line,j,-1.),kLocalSoffit),
         c.at(j,localEdge(line,j,1.),kLocalSoffit),c.at(i,right,kLocalSoffit),{0,-1,0});
    for (double side:{-1.,1.}) {
        const auto x=localEdge(line,i,side),y=localEdge(line,j,side);
        const auto n=glm::vec2(c.normal(i)*side);
        c.m.surface=kDeck;
        face(c.m,c.at(i,x,deckA),c.at(j,y,deckB),c.at(j,y,kLocalSoffit),c.at(i,x,kLocalSoffit),{n.x,0.f,n.y});
        c.m.surface=kMast;
        const double a=x-side*.15,b=y-side*.15;
        face(c.m,c.at(i,a,.84),c.at(j,b,.84),c.at(j,b,.94),c.at(i,a,.94),{n.x,0.f,n.y});
        if (c.lod==0) for (int k=0;k<5;++k) {
            const float f=k*.2f;
            boxAt(c,i,{float(glm::mix(a,b,double(f))),.41f+(r.height[j]-r.height[i])*f,float(f*r.step)},
                  {.04f,.56f,.04f});
        }
    }
    if (r.bridge[i]==1 && i%2==0 && r.bridge[(i+r.pts.size()-1)%r.pts.size()]==1) {
        const double centre=(right+left)*.5;
        const float bottom=float(c.groundAt(i,centre)-r.height[i])-1.9f;
        c.m.surface=kPier;
        if (bottom<-1.4f)
            boxAt(c,i,{float(centre),(bottom-1.14f)*.5f,0},{float((right-left)*.345),(-1.14f-bottom)*.5f,.85f});
    }
}

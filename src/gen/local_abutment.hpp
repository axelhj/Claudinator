#pragma once

// Included inside railway.cpp. Both the bank and the bridge use the
// sample's own normal, including at a change of cell or detail level.
constexpr double kLocalHalf=2.3,kLocalSoffit=-1.23;

double localEdge(const town::LocalLine& line,std::size_t i,double side) {
    const double offset=line.regional()?line.mainOffset[i]:0.;
    return side*(kLocalHalf+std::max(0.,offset*side));
}

struct LocalBank {
    glm::vec3 edge[2],shoulder[2],crest[2],drain[2],toe[2],base[2];
    bool wall[2];
};

LocalBank localBank(const Ctx& c,FillClearance& space,const town::LocalLine& line,std::size_t i,double deck) {
    LocalBank b;
    const auto& r=c.rail;
    const double h=r.height[i];
    double low=std::min(h+kLocalSoffit,c.groundAt(i,0.));
    const bool crossing=deck>0.;
    const auto prev=(i+r.pts.size()-1)%r.pts.size();
    for (int k=0;k<2;++k) {
        const double side=k ? 1. : -1.;
        const auto n=c.normal(i)*side;
        const double half=localEdge(line,i,side)*side;
        const auto edge=r.pts[i]+n*half;
        double run=crossing ? 1.7 : 2.85;
        b.wall[k]=false;
        // Don't widen level crossings or the formation down in a cutting.
        if (!crossing && h-r.ground[i]>1.) {
            const double drop=h+deck-c.plan.island().ground(edge);
            if (drop>1.45) {
                run=std::clamp(.65+1.55*drop,2.85,13.);
                // The platform has its own piers and a walkable ramp.
                for (const auto& stop:r.stations) {
                    const double delta=std::abs(i*r.step-stop.s);
                    if (side==stop.side && std::min(delta,r.length()-delta)<45.) b.wall[k]=true;
                }
                // Clamp the inside toe before neighbouring normals cross.
                for (const auto j:{prev,r.next(i)}) {
                    const auto chord=r.pts[j]-r.pts[i];
                    const double inward=glm::dot(chord,n-c.normal(j)*side);
                    if (inward>0.) run=std::min(run,.87*glm::dot(chord,chord)/inward-half);
                }
                const auto foot=edge+n*run;
                if (b.wall[k] || run<drop || h-c.plan.island().ground(foot)>run+1. ||
                    !space.allows(edge,foot,nullptr,&r)) {
                    b.wall[k]=true;
                    run=.86;
                }
            }
        }
        const double off=side*(half+run);
        const double toe=std::min(deck-.41,c.groundAt(i,off)-h-.55);
        b.edge[k]=c.at(i,side*half,deck);
        b.shoulder[k]=c.at(i,side*(half+.64),deck-.19);
        b.toe[k]=c.at(i,off,toe);
        b.crest[k]=b.shoulder[k];
        b.drain[k]=b.toe[k];
        if (!crossing && !b.wall[k] && run>3.1 && deck-toe>1.8) {
            // Exposed aggregate at the crest and a bed of drainage stone
            // along the toe break up the grass on a deposited embankment.
            Rng soil(rng::hash(c.plan.seed(),0x5011,i,k));
            b.crest[k]=glm::mix(b.shoulder[k],b.toe[k],soil.uniform(.091f,.147f));
            b.drain[k]=glm::mix(b.shoulder[k],b.toe[k],soil.uniform(.77f,.852f));
            b.crest[k].y+=.061f;
            b.drain[k].y+=.032f;
        }
        low=std::min(low,h+toe);
    }
    for (int k=0;k<2;++k) b.base[k]={b.toe[k].x,float(low-1.6),b.toe[k].z};
    return b;
}

void localEnd(const Ctx& c,std::size_t i,const LocalBank& bank,float sign) {
    const auto out=endDirection(c,i,sign);
    c.m.surface=kPier;
    // Leave precisely the deck cross-section open. Each wing shares the
    // top, ballast, slope, buried skirt and soffit edges with its neighbours.
    glm::vec3 joint[2];
    for (int k=0;k<2;++k) {
        joint[k]=bank.edge[k];
        joint[k].y=c.rail.height[i]+float(kLocalSoffit);
        const auto wing=[&](glm::vec3 a,glm::vec3 b) {
            if (glm::dot(glm::cross(a-joint[k],b-joint[k]),out)<0.f) std::swap(a,b);
            const auto uv=[](glm::vec3 p) { return glm::vec2(p.x+p.z,p.y); };
            c.m.tri(joint[k],a,b,uv(joint[k]),uv(a),uv(b));
        };
        wing(bank.edge[k],bank.shoulder[k]);
        wing(bank.shoulder[k],bank.crest[k]);
        wing(bank.crest[k],bank.drain[k]);
        wing(bank.drain[k],bank.toe[k]);
        wing(bank.toe[k],bank.base[k]);
    }
    face(c.m,joint[0],joint[1],bank.base[1],bank.base[0],out);
    if (!c.collide)
        abutmentDetail(c.m,{joint[0],bank.shoulder[0],bank.toe[0]},
                       {joint[1],bank.shoulder[1],bank.toe[1]},out,c.lod,true);
}

struct PreviousBank {
    std::size_t index=std::size_t(-1);
    LocalBank value{};
};

void localFormation(const Ctx& c,FillClearance& space,PreviousBank& last,const town::LocalLine& line,
                    std::size_t i,std::size_t j,double deckA,double deckB,bool crossing) {
    const auto& r=c.rail;
    const auto a=last.index==i ? last.value : localBank(c,space,line,i,deckA);
    const auto b=localBank(c,space,line,j,deckB);
    last={j,b};
    for (int k=0;k<2;++k) {
        const auto n=glm::vec2(c.normal(i))*(k ? 1.f : -1.f);
        c.m.surface=crossing ? kDeck : kFormation;
        face(c.m,a.edge[k],b.edge[k],b.shoulder[k],a.shoulder[k],{n.x,.8f,n.y});
        const auto band=[&](glm::vec3 a0,glm::vec3 b0,glm::vec3 b1,glm::vec3 a1) {
            // When the stone band ends, put the surviving triangle first
            // so face() can still determine winding from its area.
            if (b0==b1) {
                if (a0!=a1) face(c.m,b0,a0,a1,b1,{n.x,.55f,n.y});
            } else face(c.m,a0,b0,b1,a1,{n.x,.55f,n.y});
        };
        c.m.surface={Material::Rock,{.63f,.535f,.431f}};
        band(a.shoulder[k],b.shoulder[k],b.crest[k],a.crest[k]);
        c.m.surface=crossing ? kDeck : a.wall[k] && b.wall[k] ? kPier :
                    a.wall[k] || b.wall[k] ? kFormation : kBank;
        band(a.crest[k],b.crest[k],b.drain[k],a.drain[k]);
        c.m.surface={Material::Rock,{.49f,.445f,.383f}};
        band(a.drain[k],b.drain[k],b.toe[k],a.toe[k]);
        if (!c.collide && c.lod==0 && !crossing) {
            Rng r(rng::hash(c.plan.seed(),0x57E0,i,k));
            ballastStones(c.m,r,a.shoulder[k],b.shoulder[k],b.crest[k],a.crest[k],false);
            ballastStones(c.m,r,a.drain[k],b.drain[k],b.toe[k],a.toe[k],true);
        }
        c.m.surface=kFormation;
        face(c.m,a.toe[k],b.toe[k],b.base[k],a.base[k],{n.x,0.f,n.y});
    }
    face(c.m,a.base[0],b.base[0],b.base[1],a.base[1],{0.f,-1.f,0.f});
    if (r.bridge[(i+r.pts.size()-1)%r.pts.size()]) localEnd(c,i,a,-1.f);
    if (r.bridge[j]) localEnd(c,j,b,1.f);
}

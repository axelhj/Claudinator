#pragma once

// Keep the platform attached to its village street at both ends. Each
// span is built by its own cell, including collision when the platform
// itself is outside the player's active cell.
void regionalWalk(const Ctx& c,FillClearance& space,const town::LocalStation& st,grid::CellCoord cell) {
    const auto& walk=st.walk;
    const auto along=glm::normalize(walk.to-walk.from);
    const auto from=walk.from-along*2.15;
    const auto across=glm::dvec2(-along.y,along.x);
    const auto width=glm::vec3(across.x,0.f,across.y);
    const auto depth=glm::vec3(along.x,0.f,along.y);
    // Keep a flat landing under both sides of the diagonal platform
    // entrance. Starting the slope inside the deck left a step of up
    // to 31 cm where a steep descending walk came out from underneath.
    const auto landing=walk.from+along*2.15;
    const double length=glm::distance(landing,walk.to);
    const int spans=std::max(2,int(std::ceil(length/4.)));
    const int count=spans+1;
    const auto at=[&](int i) { return i ? glm::mix(landing,walk.to,double(i-1)/spans) : from; };
    const double start=st.platform.arrival.y-.005,end=walk.height-.025;
    const double grade=std::max(.15,std::abs(end-start)/length);
    const double rise=length*grade/spans;
    std::vector<double> h(std::size_t(count+1),start);
    for (int i=1;i<=count;++i) {
        const double ground=c.plan.island().ground(at(i));
        const double top=std::max(ground+.11,glm::mix(start,end,double(i-1)/spans));
        h[i]=std::min({top,start+(i-1)*rise,end+(count-i)*rise});
    }
    for (int i=1;i<=count;++i) h[i]=std::max(h[i],h[i-1]-rise);
    for (int i=count-1;i>=0;--i) h[i]=std::max(h[i],h[i+1]-rise);
    const auto p=[&](int i,float side,float up) {
        const auto d=at(i)-c.origin+across*double(side);
        return glm::vec3(d.x,h[i]+up,d.y);
    };
    for (int i=0;i<count;++i) {
        const auto mid=(at(i)+at(i+1))*.5;
        if (grid::cellAt(mid.x,mid.y)!=cell) continue;
        c.m.surface=kDeck;
        c.m.beam(p(i,-1.55f,-.27f),p(i+1,-1.55f,-.27f),width*3.1f,{0,.27f,0});
        if (i%2==1) {
            const double foot=c.plan.island().ground(at(i))-.5;
            if (foot<h[i]-1.4 && space.allows(at(i)-across,at(i)+across,nullptr,&c.rail)) {
                const auto top=p(i,-.61f,-.22f)-depth*.21f;
                c.m.surface=kPier;
                c.m.beam({top.x,float(foot),top.z},top,width*1.22f,depth*.42f);
            }
        }
        if (c.collide || c.lod>0 || i>=count-2) continue;
        c.m.surface=kMast;
        for (float side:{-1.48f,1.48f}) {
            c.m.beam(p(i,side,.88f),p(i+1,side,.88f),width*.066f,{0,.074f,0});
            c.m.box(p(i,side,.44f),{.042f,.49f,.042f});
        }
    }
}

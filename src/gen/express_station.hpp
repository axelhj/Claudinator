#pragma once

// The solid foundation of a country station would close an urban road.
// Carry the street-side room on a platform slab and two edge girders.
// Posts share a generous keep-out distance with the ordinary rail piers.
float hallFoundation(const Ctx& c,std::size_t i,int side) {
    constexpr float top=town::kPlatformUp;
    constexpr float centre=float(town::ExpressHall::offset);
    const town::ExpressHall hall(c.rail,i,side);
    const auto near=c.plan.roadsNear(hall.centre-55.,hall.centre+55.);
    const bool above=std::any_of(near.roads.begin(),near.roads.end(),[&](const auto& ref) {
        return hall.roads(*ref.road,[](auto,auto){});
    });
    const auto surface=[&](glm::dvec2 p) {return float(c.plan.island().ground(p)-c.rail.height[i]);};
    if (!above) return std::min(top,surface(hall.centre)-.5f);

    const auto part=[&](Surface s,float x,float y,float z,float w,float h,float d) {
        c.m.surface=s;
        boxAt(c,i,{side*(centre+x),y,z},{w,h,d});
    };
    // Two decimetres of bearing on the platform and a shallow drip edge.
    // The soffit remains above the deeper girder under the adjacent tracks.
    part(kPlatformEdge,-.31f,top-.30f,0.f,6.89f,.30f,16.28f);
    for (float x:{-5.58f,5.58f}) {
        part(kPier,x,top-.94f,0.f,.46f,.34f,16.15f);
        if (!c.collide && c.lod<2)
            part(station::iron,x,top-1.26f,0.f,.58f,.069f,16.19f);
    }
    const auto clear=[&](glm::dvec2 foot) {
        for (const auto& ref:near.roads) {
            const auto& road=*ref.road;
            for (std::size_t k=1;k<road.pts.size();++k)
                if (town::segmentDistance(foot,road.pts[k-1],road.pts[k])<road.halfCorridor()+2.1) return false;
        }
        return true;
    };
    for (float z:{-14.f,-7.f,0.f,7.f,14.f}) {
        part(kPier,0,top-.84f,z,5.13f,.24f,.27f);
        if (!c.collide && !c.lod)
            part(station::lamp,0,top-1.093f,z,.92f,.025f,.107f);
        for (float x:{-5.58f,5.58f}) {
            const auto foot=hall.world({x,z});
            if (!clear(foot)) continue;
            const float floor=surface(foot),base=floor-1.1f,cap=top-1.23f;
            if (cap-floor<.72f) continue;
            part(kPier,x,(cap+base)*.5f,z,.53f,(cap-base)*.5f,.66f);
            part(kPlatformEdge,x,cap-.185f,z,.68f,.18f,1.08f);
            if (c.collide || c.lod>1 || cap-floor<2.1f) continue;
            for (int band=0;band<3;++band)
                part(band==1 ? station::iron : kYellow,x,floor+.49f+.206f*band,z,.54f,.103f,.67f);
        }
    }
    return top;
}

void stationBuildings(const Ctx& c, std::size_t i, int buildingSide) {
    const float top = town::kPlatformUp, mid = float(town::kPlatformIn + town::kPlatformOut) * 0.5f;
    for (const float side : {-1.0f, 1.0f}) {
        c.m.surface = kMast;
        for (float z = -30.0f; z <= 30.0f; z += 15.0f) boxAt(c, i, {side * mid, top + 1.8f, z}, {0.1f, 1.8f, 0.1f});
        c.m.surface = kRoof;
        boxAt(c, i, {side * mid, top + 3.75f, 0.0f}, {2.6f, 0.15f, 31.0f});
    }

    const float x = float(buildingSide*town::ExpressHall::offset);
    const float base = hallFoundation(c,i,buildingSide);
    if (!c.collide) station::express([&](Surface s,float u,float y,float z,float w,float h,float d) {
        c.m.surface=s;
        boxAt(c,i,{u,y+top,z},{w,h,d});
    },x,mid,c.lod);
    c.m.surface = kBrick;
    boxAt(c, i, {x, (base + top + 7.0f) * 0.5f, 0.0f}, {6.5f, (top + 7.0f - base) * 0.5f, 16.0f});
    c.m.surface = kGlass;
    boxAt(c, i, {x - float(buildingSide) * 6.52f, top + 2.2f, 0.0f}, {0.04f, 1.6f, 12.0f});
    c.m.surface = kRoof;
    boxAt(c, i, {x, top + 7.15f, 0.0f}, {6.8f, 0.2f, 16.3f});

    c.m.surface = kPlatformEdge;
    for (const float side : {-1.0f, 1.0f}) boxAt(c, i, {side * mid, top + 4.1f, 45.0f}, {1.6f, 4.1f, 2.2f});
    c.m.surface = kGlass;
    boxAt(c, i, {0.0f, top + 7.6f, 45.0f}, {mid, 0.6f, 1.3f});
    c.m.surface = kRoof;
    boxAt(c, i, {0.0f, top + 6.9f, 45.0f}, {mid, 0.12f, 1.4f});
}

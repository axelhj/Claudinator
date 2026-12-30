#pragma once

// Included from viaduct.cpp. Sand aggregate in the desert, cooler cement
// on rock faces and a little moisture staining in the forest. The faces
// and bearing seats still use the same material as the adjacent spans.
template<class Builder>
void ridgeTint(Builder& b,std::size_t first) {
    const auto& land=b.plan.island();
    const auto tone=land.desert() ? glm::vec3(1.035f,.929f,.803f)
                  : land.jungle() ? glm::vec3(.895f,.934f,.903f)
                                  : glm::vec3(.976f,1.008f,1.046f);
    auto& vertices=b.m.vertices();
    for (std::size_t i=first;i<vertices.size();++i)
        if (vertices[i].material==std::uint32_t(Material::Concrete)) vertices[i].color*=tone;
}

// One recessed panel between the corner ribs of a hollow box pier.
// Both ends of the reveal taper flush before the pedestal and crosshead.
// The silhouette, shaft taper and bearing heights match the collision hull.
template<class Builder>
void ridgePanel(Builder& b,glm::dvec2 p,glm::dvec2 q,glm::dvec2 u,glm::dvec2 v,
                double low,double high,double depth0,double depth1) {
    const auto along=glm::normalize(q-p);
    const auto outer=glm::dvec2(along.y,-along.x);
    const auto wall=b.m.surface;
    const auto ring=[&](double t,double inset) {
        return std::pair{b.local(glm::mix(p,q,t)-outer*(inset*depth0),low),
                         b.local(glm::mix(u,v,t)-outer*(inset*depth1),high)};
    };
    auto start=ring(0.,0.);
    const auto panel=[&](double t,double inset,float shade) {
        const auto end=ring(t,inset);
        b.m.surface.tint=wall.tint*shade;
        b.quad(start.first,end.first,end.second,start.second,Builder::flat(outer));
        start=end;
    };
    if (!b.lod) panel(.23,0.,1.04f);
    panel(.30,1.,b.lod ? 1.f : .84f);
    panel(.70,1.,.819f);
    if (!b.lod) panel(.77,0.,.92f);
    panel(1.,0.,1.04f);
    b.m.surface=wall;
}

// The drip edge beneath the parapet shades a small recess. Build the
// three faces from the deck endpoints, keeping every streamed seam exact.
template<class Builder>
void ridgeFascia(Builder& b,glm::dvec2 a,glm::dvec2 d,double ya,double yd,glm::vec3 out) {
    const auto wall=b.m.surface;
    const auto edge=[&](double drop) { return std::pair{b.local(a,ya-drop),b.local(d,yd-drop)}; };
    auto start=edge(0.);
    const auto strip=[&](double drop,float shade) {
        const auto end=edge(drop);
        b.m.surface.tint=wall.tint*shade;
        b.quad(start.first,start.second,end.second,end.first,out);
        start=end;
    };
    strip(.14,1.07f);
    strip(.26,.55f);
    strip(kSlab,.91f);
    b.m.surface=wall;
}

// Small retroreflectors sit entirely inside the parapet's kerb line.
// Both faces are visible to traffic, including on the tightest curves.
template<class Builder>
void ridgeStud(Builder& b,const Station& a,const Station& d,double side) {
    constexpr double spacing=15.;
    const double s=std::ceil((a.s-b.v.s0-7.)/spacing)*spacing+b.v.s0+7.;
    if (s>=d.s || s>b.v.s1-5. || d.s-a.s<1.e-5) return;
    const double t=(s-a.s)/(d.s-a.s);
    const auto axis=glm::normalize(d.c-a.c),out=glm::dvec2(-axis.y,axis.x)*side;
    const auto wall=[&](const Station& q) { return q.c+q.n*((b.halfWidth-.32)*side); };
    const auto p=glm::mix(wall(a),wall(d),t);
    const double y=glm::mix(b.top(a,0.),b.top(d,0.),t)+.72;
    const auto saved=b.m.surface;
    b.m.surface={Material::TrimPaint,{.079f,.088f,.10f}};
    b.box(p,axis,out,.062,.088,y-.14,y+.14,true);
    for (double sign:{-1.,1.}) {
        const auto centre=p+axis*(.066*sign)-out*.021;
        const auto left=centre-out*.049,right=centre+out*.049;
        b.m.surface={Material::Aluminum,{1.f,.57f,.075f}};
        b.quad(b.local(left,y-.095),b.local(right,y-.095),
               b.local(right,y+.095),b.local(left,y+.095),Builder::flat(axis*sign));
    }
    b.m.surface=saved;
}

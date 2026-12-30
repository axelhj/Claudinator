#pragma once

#include "gen/armoury.hpp"

#include <algorithm>
#include <cmath>

namespace gen::armoury {

using Point=glm::vec3;

inline constexpr Surface brick{Material::Brick,{.65f,.41f,.29f}};
inline constexpr Surface stone{Material::Concrete,{.63f,.58f,.52f}};
inline constexpr Surface brass{Material::Aluminum,{.82f,.47f,.18f}};
inline constexpr Surface steel{Material::Aluminum,{.114f,.126f,.113f}};
inline constexpr Surface teal{Material::TrimPaint,{.044f,.19f,.17f}};
inline constexpr Surface oak{Material::FloorBoards,{.54f,.31f,.16f}};
inline constexpr Surface plaster{Material::Concrete,{.86f,.82f,.64f}};
inline constexpr Surface lamp{Material::Lamp,{1.14f,.83f,.49f}};
inline constexpr Surface amber{Material::Lamp,{1.32f,.42f,.058f}};

// Every navigable part has identical extents on the renderer and in
// Jolt. Retain the steps as solid treads for the character step solver.
template<class Emit>
void envelope(const Site& s,Emit box) {
    box(stone,{-halfRun,-.16f,-width},{start,s.lip,0.f});
    const float run=(end-start)/s.steps, rise=s.lip/s.steps;
    for (int i=0;i<s.steps-1;++i) {
        const float x=start+i*run,y=s.lip-(i+1)*rise;
        box(stone,{x,-.16f,-width},{x+run,y,0});
    }
    box(stone,{end-run,-.16f,-width},{halfRun,0,0});
    box(brick,{-halfRun,-.16f,-width},{halfRun,s.rim+.15f,-width+.16f});
    box(brick,{halfRun-.15f,-.16f,-width+.16f},{halfRun,s.rim+.15f,0});
    box(brick,{-halfRun,-.16f,-.12f},{doorLeft,s.rim,0});
    box(brick,{left,-.16f,0},{-halfRun,ceiling,.16f});
    box(brick,{doorRight,-.16f,-.12f},{halfRun,s.rim,0});
    box(brick,{halfRun,-.16f,0},{right,ceiling,.16f});
    box(brick,{doorLeft,2.24f,-.12f},{doorRight,s.rim,0});

    box({Material::FloorTile,{.63f,.55f,.45f}},{left,-.16f,0},{right,0,depth});
    box(plaster,{left,ceiling,0},{right,ceiling+.12f,depth});
    box(brick,{left,0,0},{left+.17f,ceiling,depth});
    box(brick,{right-.17f,0,0},{right,ceiling,depth});
    box(brick,{left+.17f,0,depth-.17f},{right-.17f,ceiling,depth});
    box(teal,{-3.51f,.0f,2.98f},{3.47f,.975f,3.8f});
    box(oak,{-3.56f,.975f,2.91f},{3.52f,1.05f,3.86f});
    box(teal,{left+.17f,.0f,.24f},{left+.74f,1.01f,2.85f});
    box(steel,{right-.68f,.0f,.72f},{right-.17f,2.19f,2.72f});
}

// Place planar letters on either face, reading left to right from the
// viewer. The gold return arrow points into the descending passage.
inline void lettering(MeshBuilder& m,Point at,Point axis,float scale,bool arrow=false) {
    const Point up(0,1,0);
    const auto line=[&](float x,float y,float a,float b) {
        const auto d=axis*(a-x)+up*(b-y);
        const auto half=glm::normalize(d)*.102f;
        const auto side=(axis*-half.y+up*glm::dot(axis,half));
        m.quad(at+scale*(axis*(a+x)+up*(b+y))*.5f,scale*(.5f*d+half),scale*side);
    };
    m.surface=lamp;
    line(-3.f,.68f,-2.f,.68f);
    line(-3.f,.68f,-3.f,-.68f);
    line(-3.f,-.68f,-2.f,-.68f);
    line(-2.f,-.68f,-2.f,-.01f);
    line(-2.f,-.01f,-2.36f,-.01f);
    line(-1.36f,.68f,-1.36f,-.68f);
    line(-1.36f,-.68f,-.38f,-.68f);
    line(-.38f,-.68f,-.38f,.68f);
    line(.29f,.68f,.29f,-.68f);
    line(.29f,.68f,1.3f,-.68f);
    line(1.3f,-.68f,1.3f,.68f);
    line(1.97f,.68f,3.f,.68f);
    line(1.97f,.68f,1.97f,0.f);
    line(1.97f,0.f,3.f,0.f);
    line(3.f,0.f,3.f,-.68f);
    line(3.f,-.68f,1.97f,-.68f);
    if (!arrow) return;
    m.surface=amber;
    line(4.14f,.68f,4.14f,-.61f);
    line(4.14f,-.61f,3.72f,-.19f);
    line(4.14f,-.61f,4.56f,-.19f);
}

// Large enough for a player to brace against, with open ironwork above
// a stone coping. Never across the entrance at the top of the steps.
template<class Emit>
void guard(const Site& s,Emit box) {
    box(steel,{-halfRun+.06f,s.rim+.15f,-width+.044f},{halfRun-.06f,s.rim+.94f,-width+.116f});
    box(steel,{halfRun-.115f,s.rim+.15f,-width+.116f},{halfRun-.035f,s.rim+.94f,-.09f});
}

inline void access(MeshBuilder& m,const Site& s,int lod) {
    const auto part=[&](Surface material,Point at,Point half) {
        m.surface=material;
        m.box(at,half);
    };
    guard(s,[&](Surface,Point a,Point b) {
        auto d=b-a;
        const bool along=d.x>d.z;
        const auto axis=along ? Point(1,0,0) : Point(0,0,1);
        const auto w=Point(d.x,0.f,d.z);
        const auto centre=(a+b)*.5f;
        part(brass,{centre.x,b.y,centre.z},w*.50f+Point(.004f,.035f,.004f));
        part(steel,{centre.x,a.y+.093f,centre.z},w*.50f+Point(0,.026f,0));
        const int n=along ? (lod ? 7 : 28) : (lod ? 2 : 8);
        const float span=glm::dot(w,axis)-.073f;
        for (int i=0;i<=n;++i) {
            const bool post=(i%(lod ? 1 : 4))==0;
            const auto p=centre+axis*(span*(float(i)/n-.5f));
            const float wide=post ? .032f : .012f;
            part(steel,p,{wide,.395f,wide});
            if (post) part(brass,p+Point(0,.437f,0),{.043f,.022f,.043f});
        }
    });
    const auto street=Point(2.55f,s.facadeBase+3.46f,s.facade+.79f);
    part(steel,street+Point(0,.37f,0),{.043f,.046f,.80f});
    part(teal,street,{.074f,.292f,.78f});
    part(brass,street-Point(0,.299f,0),{.083f,.019f,.81f});
    for (float dir:{-1.f,1.f})
        lettering(m,street+Point(dir*.080f,0,dir*.14f),{0,0,-dir},.17f,true);
    const auto alley=Point(-2.2f,s.facadeBase+2.52f,-.19f);
    part(teal,alley,{1.14f,.355f,.19f});
    part(brass,alley+Point(0,.36f,0),{1.164f,.025f,.206f});
    lettering(m,alley+Point(.19f,0,-.197f),{-1,0,0},.251f,true);
    if (lod) return;

    const float run=(end-start)/s.steps, rise=s.lip/s.steps;
    for (int i=0;i<s.steps;++i) {
        const float x=start+i*run,y=s.lip-i*rise;
        part(brass,{x-.022f,y+.005f,-.969f},{.021f,.005f,.789f});
        if (i%4==0) {
            part(steel,{x,y+.23f,-width+.17f},{.136f,.062f,.022f});
            part(lamp,{x,y+.23f,-width+.197f},{.111f,.032f,.009f});
        }
    }
    const Point a(start,s.lip+.846f,-.227f),b(end,.846f,-.227f);
    m.surface=brass;
    m.beam(a,b,{0,0,.052f},{.031f,.045f,0});
    for (int j=0;j<=4;++j)
        part(steel,glm::mix(a,b,j*.25f)+Point(0,0,.119f),{.031f,.029f,.119f});
    for (float x:{doorLeft,doorRight}) part(teal,{x,1.12f,-.067f},{.073f,1.12f,.113f});
    part(teal,{2.41f,2.24f,-.068f},{.772f,.074f,.113f});
    part(lamp,{2.41f,2.152f,-.068f},{.596f,.012f,.056f});
    part(teal,{2.41f,2.59f,-.152f},{.782f,.246f,.046f});
    lettering(m,{2.41f,2.59f,-.206f},{-1,0,0},.187f);
}

inline void furnishings(MeshBuilder& m,const Site& s,int lod) {
    access(m,s,lod);
    const auto part=[&](Surface material,Point at,Point half) {
        m.surface=material;
        m.box(at,half);
    };
    constexpr Surface walnut{Material::FloorBoards,{.31f,.157f,.067f}};
    constexpr Surface canvas{Material::Cloth,{.46f,.49f,.284f}};
    constexpr Surface black{Material::Rubber,{.19f,.18f,.18f}};
    part(walnut,{0,1.58f,4.677f},{3.59f,.9f,.033f});
    part(steel,{0,2.4f,4.37f},{3.58f,.113f,.312f});
    part(lamp,{0,2.28f,4.19f},{3.38f,.017f,.048f});
    part(teal,{-.44f,2.09f,.056f},{1.37f,.331f,.056f});
    lettering(m,{-.44f,2.09f,.117f},{1,0,0},.287f);
    for (float x:{-2.37f,0.f,2.37f}) {
        part(steel,{x,2.46f,1.72f},{.79f,.07f,.145f});
        part(lamp,{x,2.374f,1.72f},{.724f,.023f,.112f});
    }
    if (lod) return;

    // Slotted backboard, separate display bays and a brass rail. Actual
    // stock uses the player's weapon meshes and the same poses as the menu.
    for (int i=0;i<11;++i) part(black,{0,.96f+.12f*i,4.636f},{3.56f,.011f,.012f});
    for (float x:{-3.49f,-1.17f,1.17f,3.49f}) {
        part(brass,{x,1.596f,4.59f},{.021f,.682f,.048f});
        for (int i=0;i<3;++i)
            part(brass,{x+.068f,1.18f+.388f*i,4.553f},{.07f,.012f,.056f});
    }
    for (int i=0;i<7;++i) {
        const float x=-3.003f+i*.99f;
        part(walnut,{x,.486f,2.959f},{.455f,.373f,.025f});
        part(steel,{x,.476f,2.926f},{.419f,.018f,.012f});
        for (float h:{.301f,.676f})
            part(brass,{x,h,2.915f},{.096f,.017f,.024f});
    }
    part(brass,{-.021f,.103f,2.951f},{3.479f,.021f,.046f});
    part(brass,{-.021f,.938f,2.95f},{3.49f,.024f,.05f});
    part(steel,{.19f,1.126f,3.24f},{.283f,.072f,.219f});
    part(black,{.19f,1.259f,3.362f},{.247f,.121f,.088f});
    part({Material::Lamp,{.21f,.73f,.62f}},{.19f,1.27f,3.268f},{.201f,.074f,.01f});
    for (int i=0;i<9;++i) {
        const float x=.08f+(i%3)*.10f,z=3.082f+.061f*(i/3);
        part(i==8 ? brass : plaster,{x,1.206f,z},{.039f,.012f,.023f});
    }
    for (int i=0;i<3;++i) {
        const float z=1.09f+i*.602f;
        part(teal,{3.158f,1.096f,z},{.023f,.999f,.27f});
        for (int j=0;j<4;++j)
            part(steel,{3.13f,1.634f+.062f*j,z},{.012f,.012f,.184f});
        part(brass,{3.116f,1.12f,z-.15f},{.022f,.096f,.025f});
    }
    // A workbench at one end and stacked tins with contrasting seals.
    part(oak,{left+.472f,1.057f,1.541f},{.325f,.05f,1.344f});
    for (int j=0;j<4;++j) for (int i=0;i<3;++i) {
        if (j==2 && i>0) continue;
        const Point c(left+.48f,1.224f+.24f*i,.59f+.553f*j);
        part(canvas,c,{.16f,.115f,.245f});
        part(steel,c+Point(0,.098f,0),{.168f,.023f,.252f});
        part(brass,c+Point(.164f,.03f,0),{.009f,.058f,.045f});
    }
    part(steel,{-2.88f,2.313f,2.188f},{.105f,.134f,2.187f});
    for (int i=0;i<5;++i)
        part(brass,{-2.88f,2.313f,.44f+.83f*i},{.13f,.151f,.023f});
}

} // namespace gen::armoury

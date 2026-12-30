#pragma once

#include "gen/airfield_entry.hpp"
#include "gen/sandwich.hpp"

namespace gen::airside {

inline void snackBar(MeshBuilder& m,const Frame& f,bool mirror) {
    using namespace terminal;
    // f faces the runway. The two boards are fixed to the existing tower
    // shop structure. Use planar strokes for the ten lit letters per side.
    m.surface=light;
    lettering::text(m,f,0,2.77f,3.271f,"SANDWICHES",.436f,mirror);
    lettering::text(m,f,0,2.52f,-2.066f,"SANDWICHES",.436f,mirror);
    m.surface={Material::FloorTile,{.91f,.882f,.761f}};
    m.quad(f.at(0,.049f,0),f.right*2.801f,-f.out*2.815f);
    m.surface={Material::FloorBoards,{.99f,.692f,.382f}};
    m.face(f,{{-2.782f,.058f},{2.782f,2.901f}},-2.765f);
    m.surface={Material::TrimPaint,{.078f,.215f,.145f}};
    m.block(f,{{-2.762f,2.905f},{2.762f,3.238f}},-2.779f,-2.257f);
    m.surface=light;
    m.quad(f.at(0,2.897f,-2.404f),f.right*2.548f,f.out*.066f);
    // A preparation shelf with a tiled backsplash behind the food.
    m.surface={Material::FloorTile,{.87f,.891f,.739f}};
    m.face(f,{{-1.534f,.852f},{1.534f,1.996f}},-2.754f);
    m.surface=steel;
    m.block(f,{{-1.574f,1.698f},{1.574f,1.744f}},-2.768f,-2.451f);
    for (int i=0;i<8;++i) {
        const float x=-1.273f+.301f*i;
        m.surface=i%3==0 ? orange : i%2==0 ? blue : yellow;
        m.block(f,{{x-.09f,1.743f},{x+.09f,1.936f}},-2.712f,-2.53f,kNoBack);
        m.surface=concrete;
        m.face(f,{{x-.09f,1.773f},{x+.09f,1.836f}},-2.519f);
    }
    for (float end:{-1.f,1.f}) {
        const Frame side{f.at(end*2.768f,0,0),end*f.out,f.up,-end*f.right};
        m.surface={Material::TrimPaint,{.064f,.194f,.169f}};
        m.face(side,{{-2.741f,.039f},{2.741f,1.071f}});
        m.surface=yellow;
        m.block(side,{{-2.738f,1.071f},{2.738f,1.137f}},0,.043f);
        m.surface=steel;
        m.block(side,{{-1.12f,1.453f},{1.12f,2.787f}},0,.094f);
        m.surface=light;
        lettering::text(m,side,0,2.519f,.108f,"DELI",.302f,mirror);
        for (int i=0;i<3;++i) {
            const float y=1.614f+i*.243f;
            m.face(side,{{-.895f,y},{.274f+i*.113f,y+.043f}},.108f);
            m.face(side,{{.693f,y},{.876f,y+.043f}},.108f);
        }
        m.surface=yellow;
        m.face(side,{{-.933f,2.258f},{.933f,2.29f}},.108f);
        // Keep all furniture beyond the walk-in counter or on the wall.
        const float x=end*2.159f;
        m.surface=steel;
        m.block(f,{{x-.481f,.085f},{x+.481f,2.626f}},-2.773f,-2.689f);
        for (int row=0;row<5;++row) {
            const float y=.499f+.391f*row;
            m.surface=silver;
            m.face(f,{{x-.417f,y},{x+.417f,y+.053f}},-2.678f);
            for (int j=-1;j<=1;++j) {
                const float u=x+.246f*j;
                m.surface=(row+j)%2==0 ? orange : j==0 ? cyan : blue;
                m.face(f,{{u-.091f,y+.056f},{u+.091f,y+.31f}},-2.678f);
            }
        }
        m.surface=light;
        m.face(f,{{x-.413f,2.401f},{x+.413f,2.557f}},-2.678f);
    }
}

inline void cab(MeshBuilder& m,glm::vec3 centre,bool military,int lod) {
    using namespace terminal;
    const auto band=military ? khaki : navy;
    const auto mark=military ? orange : yellow;
    m.surface=band;
    m.box(centre+glm::vec3{0,8.764f,0},{3.479f,.251f,3.479f});
    // The inclined octagonal cab has a clear silhouette at runway height.
    constexpr glm::vec2 corners[]{{-.76f,1},{.76f,1},{1,.76f},{1,-.76f},
                                  {.76f,-1},{-.76f,-1},{-1,-.76f},{-1,.76f}};
    for (int i=0;i<8;++i) {
        const auto a=corners[i], b=corners[(i+1)%8];
        const auto point=[&](glm::vec2 u,float t) {
            const float r=2.762f+t*.675f;
            return centre+glm::vec3{r*u.x,8.974f+t*3.06f,r*u.y};
        };
        m.surface={Material::Glass,{.089f,.201f,.265f}};
        m.quad(point(a,0),point(b,0),point(b,1),point(a,1),{0,0},{4,0},{4,3},{0,3});
        if (lod>=2) continue;
        m.surface=steel;
        const int n=lod || i%2 ? 1 : 3;
        for (int j=0;j<n;++j) {
            const auto u=glm::mix(a,b,float(j)/n);
            const glm::vec3 off{-.056f,0,-.056f};
            m.beam(point(u,0)+off,point(u,1)+off,{.112f,0,0},{0,0,.112f});
        }
    }
    m.surface=silver;
    m.box(centre+glm::vec3{0,12.129f,0},{3.791f,.159f,3.791f});
    m.surface=band;
    m.box(centre+glm::vec3{0,12.339f,0},{3.707f,.059f,3.707f});
    if (lod>=2) return;
    m.surface=steel;
    m.box(centre+glm::vec3{0,12.689f,0},{1.15f,.297f,.941f});
    m.surface=mark;
    m.box(centre+glm::vec3{0,13.119f,0},{.198f,.174f,.198f});
    m.surface=redLamp;
    m.box(centre+glm::vec3{0,13.411f,0},{.156f,.136f,.156f});
    if (lod) return;
    m.surface=steel;
    for (float side:{-1.f,1.f}) {
        const float x=2.154f*side;
        m.box(centre+glm::vec3{x,13.379f,1.187f},{.039f,.987f,.039f},kNoBottom);
        for (float y:{13.626f,14.092f})
            m.box(centre+glm::vec3{x,y,1.187f},{.378f,.03f,.03f});
    }
}

inline void towerFinish(MeshBuilder& m,const town::Airfield& a,int lod) {
    using namespace terminal;
    const auto q=towerCentre(a);
    const glm::vec3 centre{q.x,0,q.y};
    const Frame front{centre,{-1,0,0},{0,1,0},{0,0,-1}};
    const bool mirror=air_sign::reversed(a);
    cab(m,centre,a.military,lod);
    m.surface=a.military ? khaki : navy;
    m.box(front.at(0,3.493f,3.56f),{2.916f,.173f,.69f});
    if (lod>=2) return;
    m.surface=light;
    m.quad(front.at(0,3.306f,3.833f),front.right*2.162f,front.out*.072f);
    if (!lod) snackBar(m,front,mirror);
    for (const auto& wall:footprintWalls({float(q.x)-3,float(q.y)-3},{float(q.x)+3,float(q.y)+3},0)) {
        const auto& f=wall.frame;
        m.surface=a.military ? khaki : navy;
        m.block(f,{{0,6.293f},{6,8.311f}},0,.077f);
        m.surface=a.military ? orange : yellow;
        m.face(f,{{.012f,6.314f},{5.97f,6.482f}},.092f);
        m.surface=steel;
        for (float x:{1.012f,2.357f,3.702f,5.047f})
            m.face(f,{{x-.381f,4.412f},{x+.381f,5.667f}},.015f);
        if (lod) continue;
        m.surface=light;
        lettering::text(m,f,3,7.344f,.106f,"ATC",1.109f,mirror);
        m.surface=silver;
        for (float x:{.149f,5.851f})
            m.block(f,{{x-.133f,.051f},{x+.133f,8.551f}},.01f,.143f);
        m.block(f,{{-.088f,4.31f},{6.088f,4.46f}},0,.154f);
        m.surface=steel;
        m.block(f,{{-.451f,9.834f},{6.451f,9.911f}},.354f,.419f,kAllFaces);
        for (int i=0;i<5;++i) {
            const float x=-.397f+1.692f*i;
            m.block(f,{{x-.044f,8.97f},{x+.044f,9.888f}},.348f,.426f,kAllFaces);
        }
    }
}

} // namespace gen::airside

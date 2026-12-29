#pragma once

#include "air_travel.hpp"
#include "mesh.hpp"

namespace gen::terminal {

constexpr Surface glass{Material::CarGlass,{.20f,.44f,.56f}}, silver{Material::Aluminum,{.82f,.86f,.91f}};
constexpr Surface concrete{Material::Concrete,{.58f,.59f,.55f}}, blue{Material::TrimPaint,{.02f,.24f,.56f}};
constexpr Surface steel{Material::Aluminum,{.064f,.094f,.12f}}, light{Material::Lamp,{1.14f,1.08f,.89f}};
constexpr Surface yellow{Material::TrimPaint,{.99f,.61f,.043f}}, cyan{Material::Lamp,{.37f,.8f,.96f}};

// View from the gate. The runway axis reverses on left-handed aprons.
template<class Part>
void tickets(const town::Airfield& a,int lod,Part& emit) {
    const auto at=town::travel::kiosk(a);
    const float h=town::largeAirport(a) ? .08f : 0.f;
    const auto box=[&](Surface s,float x,float y,float z,float u,float v,float w,bool solid=false) {
        emit(s,{float(at.x)+x,y+h,float(at.y)+z},{u,v,w},solid);
    };
    box(steel,0,.13f,0,.62f,.13f,.46f,true);
    box(blue,0,1.06f,0,.55f,.81f,.35f,true);
    if (lod>=2) return;
    box(steel,0,1.25f,.355f,.47f,.49f,.011f);
    box(cyan,0,1.405f,.373f,.385f,.249f,.013f);
    box(yellow,0,1.813f,.355f,.50f,.036f,.014f);
    box(yellow,-.16f,.942f,.378f,.22f,.054f,.022f);
    box(steel,-.16f,.947f,.404f,.19f,.021f,.01f);
    box(silver,.293f,.975f,.398f,.108f,.156f,.04f);
    for (int i=0;i<3;++i) for (int j=0;j<3;++j)
        box(steel,.294f+.06f*(j-1),.978f+.078f*(i-1),.45f,.019f,.021f,.012f);
    for (float sign:{-1.f,1.f}) box(steel,sign*.36f,2.38f,-.21f,.04f,.51f,.04f);
    box(blue,0,2.67f,-.19f,1.24f,.365f,.085f);
    box(yellow,0,2.293f,-.19f,1.24f,.019f,.09f);
    constexpr unsigned glyph[7][7]={{31,4,4,4,4,4,4},{14,4,4,4,4,4,14},{15,16,16,16,16,16,15},
        {17,18,20,24,20,18,17},{31,16,16,30,16,16,31},{31,4,4,4,4,4,4},{15,16,16,14,1,1,30}};
    const float flip=a.along.x*a.side.y-a.along.y*a.side.x<0 ? -1.f : 1.f;
    for (int i=0;i<7;++i) for (int j=0;j<7;++j) for (int k=0;k<5;) {
        if (!(glyph[i][j]&(16u>>k))) { ++k; continue; }
        const int from=k++;
        while (k<5 && (glyph[i][j]&(16u>>k))) ++k;
        box(light,.054f*flip*(6*i-20+.5f*(from+k-1)),2.67f+.067f*(3-j),-.093f,.027f*(k-from),.0335f,.014f);
    }
}

// One layout feeds visible geometry and the collision world. The large
// terminal keeps its old footprint, six roof bays and three boarding arms.
template<class Part>
void hall(const town::Airfield& a,int lod,Part emit) {
    if (!town::largeAirport(a)) { tickets(a,lod,emit); return; }
    const float z=float(a.apronTo())-25.f;
    const auto box=[&](Surface s,float x,float y,float v,float u,float h,float w,bool solid=true) {
        emit(s,{-18+x,y,z+v},{u,h,w},solid);
    };
    box({Material::FloorTile,{.57f,.62f,.63f}},0,.005f,0,36,.075f,12);
    for (float side:{-1.f,1.f}) {
        // Four entrances, with the principal through aisle facing the runway.
        for (float sign:{-1.f,1.f}) {
            box(concrete,sign*19.5f,.52f,side*11.87f,16.5f,.44f,.13f);
            box(glass,sign*19.5f,6.42f,side*11.87f,16.5f,5.46f,.048f);
            box(concrete,side*35.87f,.52f,sign*7.5f,.13f,.44f,4.37f);
            box(glass,side*35.87f,6.42f,sign*7.5f,.048f,5.46f,4.37f);
        }
        box(glass,0,7.99f,side*11.87f,3,3.89f,.048f);
        box(glass,side*35.87f,7.99f,0,.048f,3.89f,3.13f);
        box(blue,0,4.62f,side*11.87f,36,.52f,.18f);
        box(blue,side*35.87f,4.62f,0,.18f,.52f,11.67f);
        for (int i=-12;i<=12;++i) if (i!=0)
            box(silver,3.f*i,6,side*11.87f,.084f,6,.189f);
        for (int i=-3;i<=3;++i) if (i!=0)
            box(silver,side*35.87f,6,3.f*i,.189f,6,.084f);
        if (lod<2) {
            box(steel,0,8.35f,side*11.87f,36,.048f,.154f,false);
            box(steel,side*35.87f,8.35f,0,.154f,.048f,12,false);
            for (float sign:{-1.f,1.f}) {
                box(steel,sign*19.5f,2.42f,side*11.87f,16.5f,.048f,.154f,false);
                box(steel,side*35.87f,2.42f,sign*7.5f,.154f,.048f,4.37f,false);
            }
            box(yellow,0,4.12f,side*11.87f,3.18f,.07f,.216f,false);
            box(yellow,side*35.87f,4.12f,0,.216f,.07f,3.18f,false);
        }
    }
    for (int i=0;i<6;++i) {
        const float u=-30.f+12.f*i;
        const float rise=1.15f-.36f*std::abs(i-2.5f);
        box(silver,u,12.f+rise,0,6,rise,16.5f);
        for (float side:{-1.f,1.f}) {
            box(steel,u,5.93f,side*9.78f,.21f,5.93f,.21f);
            if (lod<2) {
                box(light,u,11.64f,side*6.28f,4.41f,.064f,.142f,false);
                box(steel,u,11.82f,side*6.28f,4.53f,.12f,.18f,false);
            }
        }
        if (lod<2) box(steel,u,11.45f,0,.15f,.31f,16.1f,false);
    }
    for (float u:{-24.f,0.f,24.f}) {
        box(silver,u,5,-21,1.85f,1.7f,9);
        box(blue,u,5,-30,2.4f,2.1f,2.4f);
        box(concrete,u,1.7f,-28,.7f,1.7f,.7f);
    }
    // Check-in islands, flight information displays and linked seats.
    for (float sign:{-1.f,1.f}) {
        for (int i=0;i<3;++i) {
            const float x=sign*(10.f+i*3.1f);
            box(blue,x,.59f,-4,1.07f,.52f,.65f);
            box(steel,x,1.16f,-4,1.14f,.055f,.72f);
            if (lod<2) {
                box(silver,x,1.37f,-4,.066f,.17f,.067f,false);
                box(steel,x,1.57f,-4,.376f,.204f,.053f,false);
                box(cyan,x,1.57f,-3.942f,.337f,.17f,.014f,false);
            }
        }
        if (lod<2) {
            box(steel,13.1f*sign,4.37f,-4,4.28f,1.08f,.12f,false);
            for (float end:{-1.f,1.f}) box(silver,13.1f*sign+3.4f*end,8.72f,-4,.036f,3.28f,.036f,false);
            for (int row=0;row<8;++row) for (int i=0;i<7;++i)
                box(i==6 ? yellow : cyan,13.1f*sign+1.12f*(i-3),5.17f-row*.222f,-3.864f,
                    .26f+.064f*((i*5+row)%4),.026f,.018f,false);
        }
        for (float aisle:{-5.8f,5.8f}) {
            box(steel,sign*26.f,.306f,aisle,4.3f,.23f,.27f);
            for (int i=-5;i<=5;++i) {
                const float x=sign*26.f+.77f*i;
                box(blue,x,.56f,aisle,.356f,.06f,.325f,false);
                box(blue,x,.91f,aisle+std::copysign(.28f,aisle),.356f,.31f,.059f);
            }
        }
    }
    tickets(a,lod,emit);
}
}

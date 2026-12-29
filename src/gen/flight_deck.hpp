#pragma once

#include "gen/aircraft.hpp"
#include "gen/shapes.hpp"
#include "mesh.hpp"

namespace gen::flight_deck {

inline const Surface lining{Material::TrimPaint,{.61f,.63f,.62f}};
inline const Surface trim{Material::TrimPaint,{.32f,.37f,.40f}};
inline const Surface rubber{Material::Rubber,{.065f,.083f,.099f}};
inline const Surface cushion{Material::Cloth,{.16f,.22f,.28f}};
inline const Surface strap{Material::Cloth,{.45f,.48f,.45f}};
inline const Surface metal{Material::Aluminum,{.69f,.72f,.76f}};
inline const Surface red{Material::TrimPaint,{.82f,.092f,.03f}};
inline const Surface light{Material::Lamp,{.90f,.83f,.68f}};

// Interior stations follow the narrowing canopy. The lower wall, window
// opening, canted shoulder and headliner share all their edge vertices.
struct Station {
    float z, width, sill, shoulder, top, crown;
    std::array<glm::vec3,8> outline(float floor) const {
        return {{{-width,floor,z},{-width,sill,z},{-width,shoulder,z},{-crown,top,z},
                 {crown,top,z},{width,shoulder,z},{width,sill,z},{width,floor,z}}};
    }
};

inline void cabin(Out& out,glm::vec3 eye,float floor,Station rear,Station post,Station brow,bool bubble) {
    const auto a=rear.outline(floor), b=post.outline(floor), c=brow.outline(floor);
    const glm::vec3 centre(0,(floor+rear.top)*.5f,rear.z);
    const auto face=[&](glm::vec3 p,glm::vec3 q,glm::vec3 r,const Surface& s) {
        tri(out,p,q,r,p+(p-eye),s);
    };
    for (int i=0;i<7;++i) {
        const bool pane=i==1 || i==5;
        const Surface& surface=i==0 || i==6 ? trim : lining;
        face(centre,a[i],a[i+1],lining);
        face(a[i],a[i+1],b[i],surface);
        face(b[i],b[i+1],a[i+1],surface);
        const float thickness=brow.width*.018f;
        if (pane || (bubble && i>=2 && i<=4)) {
            rod(out,b[i],b[i+1],thickness,trim);
            if (pane) {
                const int sill=i==1 ? i : i+1;
                rod(out,b[sill],c[sill],thickness,rubber);
            }
            continue;
        }
        face(b[i],b[i+1],c[i],surface);
        face(c[i],c[i+1],b[i+1],surface);
        if (i>=2 && i<=4) rod(out,c[i],c[i+1],thickness,rubber);
    }
    face(centre,a[7],a[0],lining);
    face(a[0],a[7],b[0],cushion);
    face(b[0],b[7],a[7],cushion);
    face(b[0],b[7],c[0],cushion);
    face(c[0],c[7],b[7],cushion);
}

// Backrest clear of the pilot's rearward sight line, with a folded lap
// cushion, webbing and metal catches on the jump seats behind the crew.
inline void seat(MeshBuilder& m,float x,float y,float z,float w,bool folded) {
    const auto at=[&](float u,float v,float d) { return glm::vec3(x+w*u,y+w*v,z+w*d); };
    m.surface=rubber;
    m.box(at(0,0,-.19f),w*glm::vec3(1.f,1.08f,.23f));
    m.surface=cushion;
    m.box(at(0,0,.03f),w*glm::vec3(.86f,1.f,.21f));
    for (float side : {-1.f,1.f}) {
        m.box(at(.89f*side,-.04f,.19f),w*glm::vec3(.098f,.86f,.16f));
        if (!folded) continue;
        rod(m.vertices(),at(.56f*side,.96f,.27f),at(.16f*side,-.49f,.31f),w*.071f,strap);
        m.surface=metal;
        m.box(at(.18f*side,-.42f,.34f),w*glm::vec3(.14f,.15f,.05f));
        m.surface=cushion;
    }
    if (folded) m.box(at(0,-1.34f,.11f),w*glm::vec3(.96f,.51f,.28f));
}

inline void door(MeshBuilder& m,float floor,float rear,float w,float h) {
    const auto at=[&](float x,float y,float z) { return glm::vec3(x*w,floor+y*h,rear+z); };
    m.surface=rubber;
    m.box(at(0,.5f,.014f),{w,h*.5f,.014f});
    m.surface=trim;
    m.box(at(0,.5f,.032f),{.94f*w,h*.487f,.009f});
    m.surface=metal;
    m.box(at(.73f,.52f,.049f),{.072f*w,.066f*h,.009f});
    m.box(at(.55f,.52f,.067f),{.23f*w,.009f*h,.013f});
    for (float y : {.14f,.48f,.83f}) m.box(at(-.96f,y,.045f),{.043f*w,.032f*h,.012f});
    m.surface=rubber;
    m.box(at(0,.18f,.046f),{.65f*w,.054f*h,.006f});
    for (int i=0;i<5;++i) {
        m.surface=trim;
        m.box(at(0,.14f+.02f*i,.055f),{.62f*w,.0055f*h,.004f});
    }
    m.surface=light;
    m.box(at(0,.91f,.046f),{.26f*w,.012f*h,.006f});
}

inline void equipmentPanel(MeshBuilder& m,float side) {
    const auto at=[&](float x,float y,float z) { return glm::vec3(x*side,2.1f+y,3.54f+z); };
    m.surface=trim;
    m.box(at(.474f,.0f,0),{.026f,.20f,.30f});
    m.surface=rubber;
    m.box(at(.443f,.06f,0),{.007f,.092f,.25f});
    for (int i=-2;i<=2;++i) {
        m.surface=metal;
        m.box(at(.433f,.06f+.032f*i,0),{.011f,.006f,.24f});
    }
    m.surface=lining;
    m.box(at(.438f,-.106f,0),{.012f,.04f,.25f});
    m.surface=rubber;
    for (float z : {-.17f,.17f}) m.box(at(.418f,-.11f,z),{.016f,.018f,.035f});
}

inline void small(Out& out,Craft craft,glm::vec3 eye,float floor,glm::vec3 panel) {
    Station rear{},post{},brow{};
    switch (craft) {
        case Craft::Cessna:
            rear={-.54f,.34f,1.58f,1.88f,2.01f,.16f};
            post={-.25f,.37f,1.58f,1.88f,2.03f,.18f};
            brow={.54f,.43f,1.61f,1.90f,2.07f,.22f};
            break;
        case Craft::Ultralight:
            rear={-.49f,.27f,1.52f,1.79f,1.92f,.12f};
            post={-.33f,.28f,1.52f,1.80f,1.93f,.12f};
            brow={.40f,.31f,1.52f,1.81f,1.97f,.15f};
            break;
        case Craft::Fighter:
            rear={2.89f,.30f,2.36f,2.66f,2.84f,.12f};
            post={3.04f,.36f,2.36f,2.74f,2.93f,.12f};
            brow={4.f,.36f,2.36f,2.74f,2.93f,.12f};
            break;
        case Craft::Heli:
        case Craft::AttackHeli:
            rear={-.53f,.62f,1.51f,1.89f,1.97f,.46f};
            post={.34f,.60f,1.51f,1.88f,1.97f,.45f};
            brow={1.18f,.51f,1.52f,1.81f,1.96f,.33f};
            break;
        case Craft::Jet:
            rear={3.03f,.50f,2.11f,2.42f,2.56f,.23f};
            post={4.36f,.51f,2.11f,2.42f,2.56f,.23f};
            brow={5.18f,.50f,2.12f,2.42f,2.56f,.23f};
            break;
        default: return;
    }
    cabin(out,eye,floor,rear,post,brow,craft==Craft::Fighter);
    MeshBuilder m(out);
    if (craft==Craft::Fighter) {
        seat(m,0,2.53f,2.99f,.20f,false);
        m.surface=trim;
        m.box({0,2.27f,3.04f},{.135f,.14f,.073f});
        m.surface=rubber;
        m.box({0,2.76f,2.99f},{.14f,.018f,.018f});
        for (int i=-3;i<=3;++i) {
            const float x=.038f*i;
            rod(out,{x-.012f,2.744f,3.009f},{x+.012f,2.776f,3.009f},.007f,
                {Material::TrimPaint,{1.f,.72f,.04f}});
        }
        return;
    }
    if (craft==Craft::Jet || craft==Craft::Cessna) {
        for (float side : {-1.f,1.f}) {
            const glm::vec3 foot(side*panel.x,eye.y-.204f,panel.z-.01f);
            const glm::vec3 top(side*panel.x*.72f,eye.y+.23f,eye.z+.34f);
            rod(out,foot,top,.033f,rubber);
            rod(out,foot+glm::vec3(0,0,.026f),top+glm::vec3(0,0,.026f),.031f,trim);
            rod(out,foot,{side*brow.width,brow.sill,brow.z},.021f,rubber);
        }
    }
    if (craft==Craft::Jet) {
        door(m,floor,rear.z,.27f,1.075f);
        for (float side : {-1.f,1.f}) {
            // Return the jamb to the outer skin so that looking obliquely
            // aft cannot reveal the inside faces of the passenger windows.
            const glm::vec3 a(post.width*side,post.sill,post.z), b(post.width*side,post.shoulder,post.z);
            const glm::vec3 c(.81f*side,1.98f,post.z), d(.61f*side,2.38f,post.z);
            const glm::vec3 outside(0,0,post.z-.1f);
            tri(out,a,b,c,outside,trim);
            tri(out,b,c,d,outside,trim);
            const glm::vec3 sill(side*brow.width,brow.sill,brow.z), end(.78f*side,1.98f,brow.z);
            tri(out,a,c,sill,outside,trim);
            tri(out,c,sill,end,outside,trim);
            equipmentPanel(m,side);
            rod(out,{.165f*side,2.55f,rear.z},{.165f*side,2.55f,post.z},.013f,trim);
            rod(out,{.165f*side,2.534f,rear.z+.1f},{.165f*side,2.534f,post.z-.1f},.007f,light);
        }
    } else if (helicopter(craft)) {
        for (float x : {-.30f,.30f}) seat(m,x,1.59f,rear.z+.12f,.25f,true);
        m.surface=trim;
        m.box({0,1.10f,-.22f},{.63f,.08f,.32f});
    } else {
        m.surface=cushion;
        m.box({0,eye.y-.13f,rear.z+.01f},{rear.width*.85f,.17f,.012f});
        for (float x : {-1.f,1.f}) {
            rod(out,{x*rear.width*.69f,eye.y+.025f,rear.z+.032f},
                    {x*rear.width*.31f,eye.y-.29f,rear.z+.032f},.01f,strap);
            for (float y : {-.06f,-.084f}) {
                m.surface=metal;
                m.box({x*rear.width*.57f,eye.y+y,rear.z+.047f},{.024f,.005f,.006f});
            }
            m.surface=rubber;
            m.box({x*rear.width*.69f,eye.y+.021f,rear.z+.041f},{.021f,.014f,.009f});
        }
    }
    m.surface=trim;
    m.box({0,post.top-.011f,post.z+.14f},{.10f,.014f,.12f});
    m.surface=light;
    m.box({0,post.top-.026f,post.z+.15f},{.056f,.004f,.056f});
}

// The overhead switch panel sits between the two seats. Switch banks,
// raised guards and annunciators read in silhouette against the headliner.
inline void overhead(MeshBuilder& m) {
    m.surface=trim;
    m.box({0,7.824f,27.47f},{.43f,.156f,.81f});
    for (float x : {-.36f,-.12f,.12f,.36f}) {
        m.surface=metal;
        m.box({x,7.66f,27.46f},{.007f,.012f,.75f});
    }
    for (int row=0;row<5;++row) {
        const float z=26.87f+.29f*row;
        for (int column=-1;column<=1;++column) {
            const float x=column*.24f;
            m.surface=rubber;
            m.box({x,7.66f,z},{.102f,.011f,.127f});
            m.surface=lining;
            m.box({x,7.645f,z-.093f},{.06f,.005f,.007f});
            for (int i=-1;i<=1;++i) {
                const float u=x+i*.062f;
                m.surface=metal;
                m.box({u,7.63f,z},{.011f,.022f,.016f});
                m.surface=row==4 && !column ? red : trim;
                m.box({u,7.611f,z},{.020f,.010f,.023f});
                m.surface=(row+column+i)%4==0 ? Surface{Material::Lamp,{.1f,.68f,.53f}} : strap;
                m.box({u,7.644f,z+.086f},{.021f,.005f,.009f});
            }
        }
    }
}

inline void airliner(Out& out,glm::vec3 eye) {
    constexpr float floor=6.10f, back=24.f;
    constexpr Station rear{back,1.94f,6.70f,7.53f,8.04f,1.18f};
    constexpr Station post{26.85f,1.82f,6.70f,7.53f,8.04f,1.18f};
    constexpr Station brow{28.39f,1.49f,6.70f,7.31f,7.69f,.83f};
    cabin(out,eye,floor-.01f,rear,post,brow,false);
    MeshBuilder m(out);
    m.surface=cushion;
    m.box({0,floor-.08f,26.53f},{2.f,.08f,2.53f});
    door(m,floor,back,.45f,1.86f);
    overhead(m);
    for (float side : {-1.f,1.f}) {
        const float x=side*1.04f;
        seat(m,x,7.03f,back+.20f,.30f,true);
        m.surface=cushion;
        m.box({x,7.51f,back+.18f},{.207f,.138f,.091f});
        m.surface=trim;
        m.box({side*1.38f,6.32f,24.27f},{.48f,.22f,.26f});
        m.box({side*1.67f,6.35f,25.65f},{.16f,.25f,1.10f});
        m.box({side*.73f,8.01f,25.39f},{.13f,.032f,1.23f});
        m.surface=light;
        m.box({side*.73f,7.974f,25.39f},{.080f,.006f,1.18f});
        for (float z : {24.46f,25.13f,25.8f,26.47f}) {
            m.surface=rubber;
            m.box({side*1.505f,6.35f,z},{.01f,.178f,.215f});
            m.surface=lining;
            m.box({side*1.493f,6.35f,z},{.006f,.162f,.2f});
            m.surface=metal;
            m.box({side*1.48f,6.43f,z},{.01f,.017f,.074f});
        }
        // Breaker panels on the sidewalls just aft of the windows.
        m.surface=trim;
        m.box({1.82f*side,7.08f,26.05f},{.059f,.35f,.48f});
        m.surface=rubber;
        m.box({1.755f*side,7.08f,26.05f},{.009f,.32f,.45f});
        for (int row=-2;row<=2;++row) {
            const float y=7.08f+.115f*row;
            m.surface=strap;
            m.box({side*1.74f,y+.048f,26.05f},{.008f,.009f,.427f});
            for (int i=-4;i<=4;++i) {
                m.surface=(row==2 && i<-2) ? red : trim;
                m.box({side*1.719f,y,26.05f+.095f*i},{.028f,.024f,.024f});
            }
        }
        rod(out,{1.44f*side,6.68f,28.74f},{1.49f*side,6.70f,brow.z},.03f,rubber);
    }
    // Guarded handle and retaining bands on the emergency bottle.
    rod(out,{.61f,6.64f,24.19f},{.61f,7.03f,24.19f},.069f,red);
    m.surface=rubber;
    for (float y : {6.72f,6.94f})
        m.box({.61f,y,24.14f},{.08f,.021f,.127f});
    rod(out,{.61f,7.03f,24.19f},{.61f,7.11f,24.19f},.026f,metal);
    rod(out,{.57f,7.11f,24.19f},{.72f,7.11f,24.19f},.018f,rubber);
}

} // namespace gen::flight_deck

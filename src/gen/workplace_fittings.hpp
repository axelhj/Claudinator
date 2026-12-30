#pragma once

#include "gen/industrial_detail.hpp"

namespace gen::works {

// Hall furniture only appears in an active, intact room. The navigation
// shell and its solid racks, benches and stairs use the same bounds as the
// street preview. All finishes sit on the interior side of those solids.
inline void lining(MeshBuilder& m,const Wall& wall,const glm::vec3* opening,
                   float radius,float top,Surface accent) {
    const auto& g=wall.frame;
    const Frame f{g.at(wall.width,0,-.19f),-g.right,g.up,-g.out};
    const auto strip=[&](float a,float b) {
        if (b-a<.06f) return;
        m.surface={Material::TrimPaint,{.235f,.315f,.342f}};
        m.face(f,{{a,.022f},{b,1.287f}},.012f);
        m.surface=accent;
        m.face(f,{{a,1.33f},{b,1.556f}},.012f);
        m.surface=iron;
        m.face(f,{{a,.018f},{b,.169f}},.025f);
    };
    if (!opening) return strip(.189f,wall.width-.189f);
    const float x=glm::dot(*opening-f.origin,f.right);
    strip(.189f,x-radius);
    strip(x+radius,wall.width-.189f);
    m.surface=iron;
    for (float a:{x-radius-.103f,x+radius})
        m.block(f,{{a,.012f},{a+.103f,top}},0,.097f,kFront|kLeft|kRight);
    m.block(f,{{x-radius-.103f,top},{x+radius+.103f,top+.118f}},0,.097f,kNoBack);
    m.surface={Material::TrimPaint,{.059f,.433f,.227f}};
    m.block(f,{{x-.596f,top+.196f},{x+.596f,top+.638f}},0,.168f,kNoBack);
    m.surface=lamp;
    lettering::text(m,f,x,top+.417f,.178f,"EXIT",.31f,false);
}

inline void joist(MeshBuilder& m,float left,float right,float y,float z) {
    if (right-left<1.f) return;
    m.surface=alloy;
    m.box({(left+right)*.5f,y-.377f,z},{(right-left)*.5f,.024f,.161f},kAllFaces);
    m.surface=iron;
    // Junction boxes and red conduit following each span.
    for (float x:{left+.253f,right-.253f})
        m.box({x,y-.169f,z+.113f},{.145f,.14f,.104f},kNoBack);
    m.surface={Material::TrimPaint,{.709f,.144f,.087f}};
    m.box({(left+right)*.5f,y-.178f,z+.142f},{(right-left-.581f)*.5f,.031f,.031f},kAllFaces);
}

inline void fixture(MeshBuilder& m,float x,float y,float z) {
    m.surface=iron;
    m.box({x,y-.461f,z},{.881f,.02f,.173f},kAllFaces & ~kTop);
    m.surface=lamp;
    for (float dz:{-.071f,.071f})
        m.quad({x,y-.488f,z+dz},{.814f,0,0},{0,0,.043f});
}

inline void hoist(MeshBuilder& m,float x,float y,float z) {
    m.surface=iron;
    // The hoist block rides two ropes. Its black lifting hook hangs below
    // the witness stripes, safely above the walkable portion of the hall.
    for (float sign:{-1.f,1.f}) {
        const Frame f{{x,y,z},{sign,0,0},{0,1,0},{0,0,sign}};
        for (int i=-1;i<=1;++i)
            m.quad(f.at(.14f*i,-2.075f,.13f),f.right*.038f,f.up*.121f+f.right*.046f);
        m.surface=yellow;
        m.block(f,{{-.387f,-.328f},{.387f,-.096f}},.309f,.328f,kFront|kBottom|kTop);
        m.surface=iron;
        for (int i=-2;i<=2;++i)
            m.quad(f.at(.146f*i,-.212f,.337f),f.right*.038f,f.up*.114f+f.right*.058f);
    }
    const glm::vec2 pts[]{{0,-2.2f},{0,-2.367f},{-.13f,-2.48f},{-.09f,-2.61f},
                           {.065f,-2.638f},{.158f,-2.508f}};
    for (int i=1;i<6;++i) {
        const glm::vec2 a=pts[i-1], b=pts[i];
        const auto side=glm::normalize(glm::vec3(a.y-b.y,b.x-a.x,0))*.072f;
        const glm::vec3 off=glm::vec3(x,y,z-.037f)-.5f*side;
        m.beam(off+glm::vec3(a,0),off+glm::vec3(b,0),side,{0,0,.074f});
    }
}

inline void equipment(MeshBuilder& m,int station,float x,float z) {
    const Frame f{{x,0,z},{0,0,-1},{0,1,0},{1,0,0}};
    if (station==2) {
        m.surface=white;
        for (int j=0;j<7;++j) {
            const float dx=.64f-j*.2f;
            m.face(f,{{dx-.07f,1.054f},{dx+.07f,1.113f}},-.309f);
        }
        m.surface=iron;
        m.block(f,{{-.72f,1.067f},{-.235f,1.156f}},.328f,.378f,kNoBack);
        m.surface=alloy;
        m.block(f,{{-.562f,1.174f},{-.411f,1.205f}},.33f,.403f,kNoBack);
        return;
    }
    const float u=station==0 ? .706f : 0, v=station==0 ? 1.302f : 2.003f;
    const float d=station==0 ? .31f : .47f;
    m.surface=iron;
    m.block(f,{{u-.136f,v-.091f},{u+.136f,v+.091f}},d-.004f,d+.063f,kNoBack);
    m.surface={Material::Lamp,{.319f,1.174f,.562f}};
    m.face(f,{{u-.108f,v-.034f},{u-.022f,v+.048f}},d+.075f);
    m.surface={Material::TrimPaint,{.961f,.097f,.029f}};
    m.block(f,{{u+.042f,v-.035f},{u+.102f,v+.035f}},d+.058f,d+.106f,kNoBack);
    if (station==0) {
        m.surface=alloy;
        for (float u:{-.509f,.509f})
            m.block(f,{{u-.031f,1.138f},{u+.031f,1.412f}},-.131f,.131f);
        m.surface=iron;
        m.block(f,{{-.274f,1.127f},{-.046f,1.321f}},.239f,.397f);
        m.surface=alloy;
        m.block(f,{{-.198f,1.293f},{-.126f,1.362f}},.082f,.31f);
        m.block(f,{{-.239f,1.168f},{-.074f,1.21f}},.388f,.488f);
    } else {
        m.surface=alloy;
        m.block(f,{{-.031f,1.262f},{.031f,1.421f}},.078f,.143f);
        m.beam(f.at(-.197f,1.946f,.291f),f.at(-.444f,1.63f,.343f),
               f.right*.038f,f.out*.059f);
        m.surface=rubber;
        m.block(f,{{-.487f,1.57f},{-.385f,1.672f}},.309f,.433f);
    }
}

inline void rackEnd(MeshBuilder& m,float x,float z,int row,Surface accent) {
    const Frame f{{x,0,z}};
    m.surface=yellow;
    for (float dx:{-.56f,.56f})
        m.block(f,{{dx-.074f,.026f},{dx+.074f,.522f}},1.066f,1.207f,kNoBack);
    m.surface=iron;
    m.block(f,{{-.615f,1.933f},{.615f,2.526f}},1.152f,1.24f);
    m.surface=accent;
    m.face(f,{{-.592f,1.958f},{-.431f,2.497f}},1.251f);
    m.surface=white;
    const char id[]{'A',char('0'+row/10%10),char('0'+row%10)};
    lettering::text(m,f,.081f,2.235f,1.251f,{id,3},.407f,false);
}

inline void package(MeshBuilder& m,float x,float z,float base,float top,int tier,bool active) {
    // Replace the solid label block passing through the carton with
    // stickers on the two aisle-facing sides. Keep the street preview cheap.
    m.surface=white;
    for (float sign:{-1.f,1.f})
        m.quad({x+.491f*sign,base+.31f,z},{0,0,-.14f*sign},{0,.08f,0});
    if (!active) return;
    m.surface={Material::TrimPaint,{.754f,.597f,.389f}};
    m.quad({x,top+.009f,z},{.479f,0,0},{0,0,-.052f});
    m.quad({x,.5f*(base+top),z+.462f},{.046f,0,0},{0,.5f*(top-base),0});
    if (tier>1) return;
    for (float sign:{-1.f,1.f}) {
        const Frame f{{x,base+.31f,z},{0,0,-sign},{0,1,0},{sign,0,0}};
        m.surface=iron;
        m.face(f,{{-.109f,.017f},{.082f,.049f}},.498f);
        for (float dx:{-.105f,-.036f,.009f,.057f})
            m.face(f,{{dx,-.057f},{dx+.02f,-.008f}},.498f);
    }
}

} // namespace gen::works

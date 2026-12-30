#pragma once

#include "gen/sandwich.hpp"
#include "gen/service_letters.hpp"

namespace gen::fuelling {

constexpr Surface iron{Material::Aluminum,{.107f,.136f,.159f}};
constexpr Surface ivory{Material::TrimPaint,{.961f,.953f,.884f}};
constexpr Surface zinc{Material::Aluminum,{.687f,.706f,.729f}};
constexpr Surface amber{Material::TrimPaint,{1.297f,.665f,.035f}};
constexpr Surface lit{Material::Lamp,{1.019f,.967f,.846f}};
constexpr Surface orange{Material::Lamp,{1.192f,.601f,.059f}};
constexpr Surface green{Material::TrimPaint,{.039f,.443f,.216f}};

inline Surface brand(const Placement& p) {
    return {Material::TrimPaint,p.seed%2 ? glm::vec3(.035f,.255f,.7f) : glm::vec3(.89f,.045f,.017f)};
}

inline void mark(MeshBuilder& m,const Frame& f,float x,float y,float depth,float r) {
    // Swept drop set beside the station's name.
    m.surface=orange;
    m.polygon(f,{{x,y+1.29f*r},{x-.67f*r,y-.128f*r},{x-.59f*r,y-.611f*r},
                 {x-.294f*r,y-.869f*r},{x+.234f*r,y-.895f*r},{x+.621f*r,y-.533f*r},
                 {x+.732f*r,y-.066f*r}},depth);
    m.surface=lit;
    m.polygon(f,{{x+.296f*r,y+.146f*r},{x-.109f*r,y-.502f*r},{x+.14f*r,y-.632f*r},
                 {x+.392f*r,y-.412f*r}},depth+.012f);
}

inline void mast(MeshBuilder& m,const Frame& base,std::uint64_t seed,int lod) {
    for (float sign:{-1.f,1.f}) {
        const Frame f{base.at(-9.1f,0,-1.34f),-sign*base.out,base.up,sign*base.right};
        mark(m,f,-.712f,7.596f,.383f,.477f);
        m.surface=lit;
        lettering::text(m,f,.396f,7.572f,.384f,"Odd",.726f,false);
        m.face(f,{{-1.144f,6.937f},{1.144f,6.984f}},.382f);
        m.surface=iron;
        m.block(f,{{-1.187f,4.271f},{1.187f,6.452f}},.209f,.307f,kNoBack);
        constexpr std::string_view grade[]{"D","95","98"};
        for (int i=0;i<3;++i) {
            const float y=4.63f+i*.72f;
            m.surface=i==0 ? zinc : i==1 ? green : amber;
            m.face(f,{{-1.085f,y-.256f},{-.417f,y+.256f}},.321f);
            if (lod) continue;
            m.surface=i==1 ? lit : iron;
            lettering::text(m,f,-.754f,y,.336f,grade[i],.383f,false);
            m.surface=orange;
            const auto v=(seed%5)*3+45+i*11;
            const char price[]{'1','.',char('0'+v/10),char('0'+v%10),'9'};
            lettering::text(m,f,.372f,y,.327f,{price,5},.385f,false);
        }
    }
}

inline void hose(MeshBuilder& m,const Frame& f,Surface colour) {
    // The full loop and handle remain inside the 72 cm island half-width.
    m.surface={Material::Rubber,{.065f,.071f,.077f}};
    constexpr glm::vec3 path[]{{.459f,1.174f,-.193f},{.619f,1.083f,-.217f},
        {.668f,.516f,-.203f},{.666f,.357f,-.139f},{.655f,.304f,.077f},
        {.641f,.419f,.203f},{.602f,1.057f,.17f}};
    for (unsigned i=1;i<7;++i) {
        const auto a=f.at(path[i-1]),b=f.at(path[i]);
        const auto axis=glm::normalize(b-a);
        const auto u=glm::normalize(glm::cross(axis,f.right))*.047f,v=glm::cross(axis,u);
        m.beam(a-.5f*(u+v),b-.5f*(u+v),u,v);
    }
    m.surface=iron;
    m.block(f,{{.458f,.968f},{.541f,1.684f}},.041f,.274f);
    m.surface=colour;
    m.beam(f.at(.555f,1.023f,.117f),f.at(.532f,1.421f,.094f),f.right*.084f,f.out*.123f);
    m.block(f,{{.496f,1.397f},{.637f,1.537f}},.057f,.242f);
    m.surface=zinc;
    m.beam(f.at(.537f,1.529f,.113f),f.at(.478f,1.712f,.118f),f.right*.059f,f.out*.062f);
    m.surface=iron;
    m.block(f,{{.573f,1.157f},{.66f,1.28f}},.128f,.194f);
}

inline void dispenser(MeshBuilder& m,const Frame& f,int number,int lod) {
    const char n=char('1'+number);
    for (float sign:{-1.f,1.f}) {
        const Frame face{f.origin,sign*f.right,f.up,sign*f.out};
        m.surface=iron;
        m.face(face,{{-.387f,1.367f},{.387f,1.829f}},.386f);
        m.surface=lit;
        lettering::text(m,face,0,1.609f,.399f,{&n,1},.299f,false);
        if (lod) continue;
        m.surface=ivory;
        m.block(face,{{-.434f,.348f},{.434f,1.121f}},.323f,.355f,kNoBack);
        m.surface=iron;
        m.face(face,{{-.288f,.708f},{.288f,1.069f}},.368f);
        m.surface={Material::Lamp,{.372f,.897f,.727f}};
        m.face(face,{{-.215f,.949f},{.219f,1.013f}},.38f);
        m.surface=zinc;
        for (float x:{-.178f,-.057f,.064f,.185f})
            m.face(face,{{x-.037f,.785f},{x+.037f,.861f}},.381f);
        m.surface=amber;
        m.face(face,{{-.155f,.495f},{.155f,.567f}},.37f);
        hose(m,face,sign<0 ? green : amber);
    }
}

inline void canopy(MeshBuilder& m,const Frame& f,int lod) {
    const Frame front{f.at(0,0,-2.085f)};
    m.surface=iron;
    m.block(front,{{-1.656f,4.873f},{1.656f,5.689f}},-.137f,.125f,kNoBack);
    mark(m,front,-1.09f,5.251f,.142f,.293f);
    m.surface=lit;
    lettering::text(m,front,.101f,5.261f,.172f,"Odd",.457f,false);
    for (float side:{-1.f,1.f}) {
        m.surface=lit;
        const float x=4.67f*side;
        m.face(front,{{x-3.368f,5.206f},{x+3.368f,5.264f}},.028f);
        const Frame edge{f.at(8.935f*side,0,-7.95f),-side*f.out,f.up,side*f.right};
        lettering::text(m,edge,0,5.264f,.033f,"Odd",.395f,false);
        for (float u:{-3.163f,3.163f})
            m.face(edge,{{u-2.267f,5.192f},{u+2.267f,5.269f}},.031f);
    }
    for (int lane=0;lane<3;++lane) {
        const float x=5.6f*(lane-1);
        m.surface=iron;
        m.block(f,{{x-.344f,.263f},{x+.344f,.536f}},-8.294f,-7.606f,kNoBottom);
        m.block(f,{{x-.394f,4.264f},{x+.394f,4.683f}},-8.344f,-7.556f);
        m.surface=amber;
        for (float sign:{-1.f,1.f}) {
            const Frame at{f.at(x,0,-7.95f),f.right*sign,f.up,f.out*sign};
            m.block(at,{{-.321f,3.323f},{.321f,4.143f}},.24f,.317f,kNoBack);
            m.surface=iron;
            const char n=char('1'+lane*2+(sign<0));
            lettering::text(m,at,0,3.733f,.331f,{&n,1},.552f,false);
            m.surface=amber;
        }
        if (lod) continue;
        m.surface=zinc;
        m.block(f,{{x-.109f,4.487f},{x+.109f,4.694f}},-13.53f,-2.414f,kAllFaces&~kTop);
        m.surface=lit;
        for (float sign:{-1.f,1.f}) for (float v:{-9.34f,-6.56f})
            m.quad(f.at(x+1.88f*sign,4.607f,v),f.right*.153f,f.out*.822f);
        m.surface=ivory;
        for (float side:{-1.f,1.f}) {
            const float u=x+side*.898f;
            m.quad(f.at(u,.016f,-7.95f),f.right*.053f,-f.out*2.569f);
            for (float z:{-10.466f,-5.434f})
                m.quad(f.at(x+side*.422f,.016f,z),f.right*.422f,-f.out*.053f);
        }
    }
}

} // namespace gen::fuelling

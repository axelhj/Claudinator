#pragma once

#include "gen/colliders.hpp"
#include "gen/dugout_cut.hpp"
#include "gen/service_letters.hpp"
#include "gen/port_access.hpp"

#include <algorithm>
#include <array>

namespace gen::carport {

// The vehicle lane runs from the driveway into a separately supported
// annex. The rooms above ground can stream in and out independently.
struct Lane {
    glm::vec2 front,right,start;
    float base,length,footing;
    bool underground,police;
    explicit Lane(const Placement& p)
        : front(p.forward),right(p.forward.y,-p.forward.x),
          start(p.centre+right*p.drive.start.x+front*p.footprint.max.y),
          base(p.base),length(p.carport==Carport::Underground ? p.footprint.size().y : bay+.76f),
          footing(p.footing),underground(p.carport==Carport::Underground),police(policeFacility(p.facility)) {}
    glm::vec2 centre() const { return start-front*(.5f*length); }
    glm::vec3 at(float x,float y,float depth) const {
        const auto p=start+right*x-front*depth;
        return {p.x,base+y,p.y};
    }
    Frame face(float depth) const {
        return {at(0,0,depth),{right.x,0,right.y},{0,1,0},{front.x,0,front.y}};
    }
    float parkingFloor() const { return underground ? sill-drop : sill; }
    float parkingCentre() const { return length-.5f*bay-.24f; }

    // A short easing grade at each end prevents a low sill or long
    // wheelbase from grounding where the slope meets the level slabs.
    template<class Surface>
    void grade(Surface emit) const {
        if (!underground) return emit(0.f,length,sill,sill);
        const auto bottom=parkingFloor();
        const float run=length-bay-.22f;
        const float easing=1.95f,transition=.5f*drop*easing/(run-easing);
        emit(0.f,easing,sill,sill-transition);
        emit(easing,run-easing,sill-transition,bottom+transition);
        emit(run-easing,run,bottom+transition,bottom);
        emit(run,length,bottom,bottom);
    }

    template<class Box>
    void structure(Box box) const {
        constexpr Surface concrete{Material::Concrete,{.63f,.642f,.662f}};
        constexpr Surface cap{Material::Concrete,{.742f,.762f,.774f}};
        constexpr Surface posts{Material::Aluminum,{.18f,.22f,.26f}};
        const auto floor=parkingFloor();
        const auto low=std::min(footing-base,floor-.31f);
        const auto wall=[&](float x,float a,float b,float h,Surface material) {
            box(material,x-.112f,low,a,x+.112f,h,b);
        };
        if (underground) {
            for (float x:{half-.112f,.112f-half}) {
                wall(x,0,length,.65f,concrete);
                box(posts,x-.112f,.65f,0,x+.112f,3.16f,3.54f);
            }
            box(cap,-half,3.14f,0,half,3.41f,3.55f);
            box(concrete,-half,.132f,length-bay-.23f,half,.58f,length);
        } else {
            for (float x:{half-.112f,.112f-half}) {
                for (auto z:{.12f,3.54f,length-.53f})
                    box(posts,x-.112f,.04f,z,x+.112f,3.16f,z+.28f);
                wall(x,0,length,.04f,concrete);
            }
            box(cap,-half,3.14f,0,half,3.41f,length);
        }
        box(concrete,-half,low,length-.24f,half,underground ? .562f : 3.14f,length);
        box(concrete,-half,low,0,half,floor-.015f,length);
    }

    void cut(std::vector<Vertex>& ground) const {
        if (underground) cutPaving(ground,centre(),front,{half-.094f,.5f*length-.028f},base+.5f);
    }

    void surface(MeshBuilder& m) const {
        m.surface={Material::Concrete,{.446f,.462f,.493f}};
        grade([&](float a,float b,float from,float to) {
            const float edge=half-.096f;
            m.quad(at(-edge,from,a),at(edge,from,a),at(edge,to,b),at(-edge,to,b),
                   {-edge,a},{edge,a},{edge,b},{-edge,b});
        });
    }

    void collide(std::vector<ColliderBox>& out) const {
        structure([&](Surface,float x0,float y0,float a,float x1,float y1,float b) {
            out.push_back({at((x0+x1)*.5f,(y0+y1)*.5f,(a+b)*.5f),
                           {(x1-x0)*.5f,(y1-y0)*.5f,(b-a)*.5f},front});
        });
    }

    void draw(MeshBuilder& m,int lod) const {
        structure([&](Surface finish,float x0,float y0,float a,float x1,float y1,float b) {
            m.surface=finish;
            m.block(face(0),{{x0,y0},{x1,y1}},-b,-a,kAllFaces);
        });
        if (lod>=2) return;
        surface(m);
        const auto gate=face(0);
        const Surface enamel{Material::TrimPaint,{.898f,.913f,.867f}};
        const Surface yellow{Material::TrimPaint,{.968f,.721f,.138f}};
        const Surface steel{Material::Aluminum,{.111f,.132f,.152f}};
        const Surface accent{Material::TrimPaint,police ? glm::vec3(.055f,.145f,.35f) : glm::vec3(.056f,.252f,.221f)};
        m.surface=accent;
        m.block(gate,{{-half,2.77f},{half,3.57f}},-.12f,.09f,kAllFaces);
        m.surface=enamel;
        lettering::text(m,gate,0,3.167f,.104f,police ? "PATROL" : underground ? "P -1" : "P",.435f,false);
        for (float side:{-1.f,1.f}) {
            m.surface=yellow;
            for (int j=0;j<3;++j) {
                const float x=side*(1.56f+.264f*j);
                m.quad(gate.at(x,3.18f,.111f),gate.right*.078f,(gate.up+gate.right*.49f)*.214f);
            }
        }
        if (lod) return;
        for (float side:{-1.f,1.f}) {
            const float x=side*(half-.112f);
            m.surface=steel;
            m.block(gate,{{x-.116f,.12f},{x+.116f,1.66f}},-.11f,.058f,kAllFaces);
            m.surface=yellow;
            for (int j=0;j<5;++j) {
                const auto y=.168f+j*.296f;
                m.face(gate,{{x-.116f,y},{x+.116f,y+.14f}},.074f);
            }
            const auto back=length-.41f;
            const auto h=parkingFloor()+.011f;
            m.surface=enamel;
            const auto u=side*1.564f;
            m.quad(at(u,h,back-2.87f),gate.right*.047f,gate.out*(-2.84f));
            m.surface=yellow;
            m.block(gate,{{u-.084f,h+.01f},{u+.084f,h+.26f}},-back,-back+.15f,kAllFaces);
            if (!underground) continue;
            for (float z=3.67f;z<length-bay-.58f;z+=2.05f) {
                m.surface=steel;
                m.block(gate,{{x-.058f,.61f},{x+.058f,1.18f}},-z-.06f,-z+.06f,kAllFaces);
                m.surface={Material::Lamp,{.91f,.64f,.224f}};
                m.block(gate,{{x-.067f,1.15f},{x+.067f,1.24f}},-z-.067f,-z+.067f,kAllFaces);
            }
        }
        for (bool far:{false,true}) {
            const float y=far && underground ? .094f : 3.112f;
            const float z=far ? length-3.1f : 1.17f;
            m.surface=steel;
            m.block(gate,{{-.81f,y-.043f},{.81f,y+.042f}},-z-.106f,-z+.106f,kAllFaces);
            m.surface={Material::Lamp,{1.037f,1.1f,1.27f}};
            m.quad(at(0,y-.047f,z),gate.right*.74f,gate.out*.074f);
        }
    }
};

}

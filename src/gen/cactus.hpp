#pragma once

#include "gen/plant_parts.hpp"
#include "gen/plants.hpp"

#include <cmath>
#include <initializer_list>

namespace gen {

// Loft a fluted stem around each elbow. The cross-section follows the
// centreline so both flanks of a branch curl upwards without open seams.
inline std::vector<Vertex> cactusMesh(Model species,int lod) {
    std::vector<Vertex> mesh;
    const bool barrel=species==Model::BarrelCactus;
    const int sides=lod ? 7 : barrel ? 28 : 22;
    const auto green=barrel ? glm::vec3(.18f,.31f,.077f) : glm::vec3(.086f,.24f,.121f);
    struct Section { float radial,height,radius; };
    const auto shoot=[&](float angle,std::initializer_list<Section> sections) {
        const glm::vec3 across(std::cos(angle),0,std::sin(angle)),up(0,1,0);
        const glm::vec3 along=glm::cross(up,across);
        const auto centre=[&](Section a){return across*a.radial+up*a.height;};
        const auto point=[&](int i,int j) {
            const auto* s=sections.begin()+j;
            const auto p=centre(*s);
            const auto prev=j ? s-1 : s;
            const auto next=s+1==sections.end() ? s : s+1;
            const auto chord=centre(*next)-centre(*prev);
            const auto axis=glm::normalize(chord);
            const auto x=glm::cross(along,axis);
            const float a=6.2831853f*float(i%sides)/sides;
            const auto radial=x*std::cos(a)+along*std::sin(a);
            const float f=lod ? 1.f : (i&1 ? .84f : 1.f);
            const auto n=glm::normalize(radial+axis*((prev->radius-next->radius)/glm::length(chord)));
            const float light=(.65f+.35f*glm::smoothstep(-.2f,.74f,p.y))*(lod ? .9f : (i&1 ? .54f : 1.18f));
            return Vertex{p+radial*(f*s->radius),n,{float(i)/sides,p.y},green*light,unsigned(Material::Cloth),0};
        };
        for (int j=1;j<int(sections.size());++j) for (int i=0;i<sides;++i) {
            const auto a=point(i,j-1),b=point(i+1,j-1),c=point(i+1,j),d=point(i,j);
            mesh.insert(mesh.end(),{a,b,c,a,c,d});
        }
        const auto cap=centre(*std::prev(sections.end()));
        for (int i=0;i<sides;++i)
            mesh.insert(mesh.end(),{point(i,int(sections.size())-1),point(i+1,int(sections.size())-1),
                Vertex{cap,up,{.5f,.5f},green,unsigned(Material::Cloth),0}});
    };
    if (barrel) {
        shoot(0,{{0,-.17f,.20f},{0,.09f,.37f},{0,.33f,.41f},{0,.55f,.34f},{0,.69f,.21f},{0,.73f,.08f}});
        shoot(.1f,{{.39f,-.2f,.13f},{.48f,.12f,.18f},{.48f,.26f,.13f},{.48f,.31f,.052f}});
    } else {
        shoot(0,{{0,-.42f,.19f},{0,.45f,.202f},{.06f,2.1f,.236f},{0,3.54f,.195f},{0,3.68f,.155f},{0,3.76f,.062f}});
        shoot(.31f,{{.04f,1.67f,.13f},{.52f,1.69f,.15f},{.74f,1.81f,.159f},
                      {.85f,2.05f,.149f},{.84f,2.99f,.128f},{.84f,3.08f,.062f}});
        shoot(3.21f,{{.01f,1.13f,.106f},{.37f,1.16f,.12f},{.54f,1.33f,.128f},
                       {.58f,1.55f,.128f},{.61f,2.27f,.10f},{.61f,2.35f,.036f}});
        shoot(4.79f,{{.04f,2.15f,.083f},{.32f,2.21f,.1f},{.46f,2.36f,.097f},
                       {.47f,2.68f,.085f},{.47f,2.75f,.036f}});
    }
    if (!lod) {
        // Sun-bleached areoles sit at intervals along the outer ribs.
        const int rows=barrel ? 4 : 16;
        const float spacing=barrel ? .107f : .204f;
        for (int i=0;i<sides;i+=2) for (int j=0;j<rows;++j) {
            const float a=6.2831853f*i/sides;
            const glm::vec3 dir(std::cos(a),0,-std::sin(a));
            const float h=.13f+spacing*(j+.22f*(i%4));
            const float radius=barrel ? .41f-.29f*std::abs(h-.33f) :
                .235f-.024f*std::abs(h-2.1f);
            const float offset=barrel ? 0.f : .06f*glm::max(0.f,1.f-std::abs(h-2.1f)/1.56f);
            const auto p=glm::vec3(offset,h,0.f)+dir*(radius-.022f);
            plant::tube(mesh,p,p+dir*.049f+glm::vec3(0,.026f,0),.014f,.001f,3,
                        {Material::Cloth,{.86f,.67f,.33f}});
        }
        // A ring of ruby fruits surrounding the growing tip.
        Rng rng(0xC4C7);
        const glm::vec3 top=barrel ? glm::vec3(0,.71f,0) : glm::vec3(.80f,3.066f,.26f);
        for (int i=0;i<6;++i) {
            const auto a=1.0472f*i;
            const auto p=top+glm::vec3(std::cos(a),0,std::sin(a))*(barrel ? .128f : .07f);
            plant::blob(mesh,p,{.034f,rng.uniform(.058f,.106f),.034f},0,.04f,rng,p-glm::vec3(0,.12f,0),
                        {Material::Cloth,{.81f,.092f,.039f}});
        }
    }
    return mesh;
}
}

#pragma once

#include "gen/plant_parts.hpp"
#include "gen/plants.hpp"

#include <algorithm>
#include <cmath>

namespace gen::woodland {

using V=glm::vec3;
using Mesh=std::vector<Vertex>;
using plant::Brush;
inline constexpr V up(0,1,0);
inline V radial(float a) { return {std::cos(a),0,std::sin(a)}; }

inline void blade(Mesh& v,V a,V b,V c,V tint,Material mat=Material::Leaves) {
    auto n=glm::cross(b-a,c-a);
    if (n.y<0) n=-n;
    n=glm::normalize(n+.4f*up*glm::length(n));
    const auto put=[&](V p,float light) {
        plant::vertex(v,p,n,{p.x+p.y,p.z+.4f*p.y},{mat,tint*light});
    };
    put(a,.81f);
    put(b,.97f);
    put(c,1.08f);
}

inline void sedge(Mesh& v,Rng& r) {
    for (int i=0;i<34;++i) {
        const auto d=radial(i*2.39996f+r.uniform(-.24f,.24f));
        const auto side=glm::cross(d,up);
        const float h=r.uniform(.55f,1.f), reach=r.uniform(.24f,.4f)*(1.54f-h);
        const auto root=d*r.uniform(.01f,.115f)-.054f*up;
        const auto waist=root+up*(.69f*h)+d*(.25f*reach);
        const auto tip=root+up*h+d*reach+side*r.uniform(-.12f,.12f);
        const auto w=side*r.uniform(.009f,.021f);
        const auto c=glm::mix(V(.84f,1.06f,.62f),V(1.9f,1.78f,.69f),r.uniform());
        blade(v, root-w,root+w,waist+w*.79f,c*.58f);
        blade(v, root-w,waist+w*.79f,waist-w*.79f,c*.73f);
        blade(v, waist-w*.79f,waist+w*.79f,tip,c);
        if (i%10==0) {
            const auto plume=tip+.134f*up+.073f*d;
            blade(v,tip-w*.24f,tip+w*.24f,plume,V(1.9f,1.84f,1.34f));
            for (float j:{.2f,.43f,.64f,.81f}) {
                const auto p=glm::mix(tip,plume,j);
                for (float s:{-1.f,1.f})
                    blade(v,p,p+.013f*up,p+.034f*up+.02f*d+s*.018f*side,{.71f,.50f,.18f},Material::TrimPaint);
            }
        }
    }
}

inline void fern(Mesh& v,Rng& r) {
    for (int i=0;i<7;++i) {
        const auto d=radial(i*2.39996f);
        const auto side=glm::cross(d,up);
        const float h=r.uniform(.49f,.95f);
        const auto c=glm::mix(V(.51f,1.02f,.75f),V(1.38f,1.76f,.58f),r.uniform());
        const auto stem=[&](float t) {
            const float arch=1.56f-h;
            return d*(.72f*arch*t*t+.06f*t)+up*(1.46f*h*t-(1.14f-.51f*h)*h*t*t-.043f);
        };
        for (int j=0;j<7;++j) {
            const auto a=stem(j/7.f),b=stem((j+1)/7.f);
            const auto w=.006f*side;
            blade(v,a-w,a+w,b+w,c);
            blade(v,a-w,b+w,b-w,c);
            if (!j) continue;
            const auto at=glm::mix(a,b,.72f);
            const float width=.143f*std::sin((j+.5f)*.445f);
            for (float s:{-1.f,1.f}) {
                const auto vein=width*s*side;
                const auto tip=at+vein+.042f*d+.009f*up;
                blade(v,glm::mix(a,b,.14f),b,tip,c*(s<0.f ? .88f : 1.05f));
                blade(v,glm::mix(a,b,.08f),at+.55f*vein,at+vein-.017f*up,c*.82f);
            }
        }
    }
}

inline void blooms(Mesh& v,Rng& r) {
    const V sage(.92f,1.38f,1.13f);
    for (int i=0;i<4;++i) {
        const auto d=radial(i*2.39996f);
        const auto root=.12f*d-.05f*up;
        const auto head=root+d*.13f+up*r.uniform(.48f,.78f);
        plant::tube(v,root,head,.0065f,.003f,3,{Material::Leaves,sage});
        for (int j=0;j<7;++j) {
            const auto a=glm::mix(root,head,.16f+j*.106f);
            const auto f=radial(j*2.39996f+i);
            const auto b=a+.06f*up+.17f*f,w=.032f*glm::cross(f,up);
            const auto m=glm::mix(a,b,.45f)+.036f*up;
            blade(v,a,m+w,b,sage*.85f);
            blade(v,a,m-w,b,sage);
        }
        const V hue=i%3==0 ? V(.60f,.39f,.79f) : V(.91f,.82f,.72f);
        for (int j=0;j<6;++j) {
            const auto f=radial(j*1.0472f);
            const auto m=head+f*.045f+up*r.uniform(.004f,.02f),w=.015f*glm::cross(f,up);
            blade(v,head,m-w,m+w,hue,Material::TrimPaint);
        }
        plant::blob(v,head+up*.008f,{.013f,.011f,.013f},0,.08f,r,root,
                    {Material::TrimPaint,{.96f,.46f,.036f}});
    }
}

inline void tropical(Mesh& v,Rng& r,bool flower) {
    const auto green=V(.65f,1.26f,1.12f);
    for (int i=0;i<6;++i) {
        const auto d=radial(i*2.39996f);
        const auto side=glm::cross(d,up);
        const float h=r.uniform(.58f,1.10f);
        const auto start=.22f*d+up*(h*.62f);
        const auto dir=d*r.uniform(.52f,.81f)+up*(h-.89f);
        const auto leaf=green*r.uniform(.78f,1.23f);
        plant::tube(v,up*-.058f,start,.014f,.009f,4,{Material::Leaves,leaf*1.15f});
        const float width=flower ? .096f : .224f;
        const auto rib=[&](float t) { return start+dir*t+up*(.82f*t*(1.f-t)); };
        const auto margin=[&](float t,float sign) {
            const float w=width*std::sin(3.14159f*(t*.97f+.02f));
            return rib(t)+sign*w*side-up*(w*.36f);
        };
        for (int j=0;j<6;++j) {
            const float t0=j/6.f,t1=(j+1)/6.f;
            const auto a=rib(t0),b=rib(t1);
            for (float s:{-1.f,1.f}) {
                const auto edge=margin(t0,s),next=margin(t1,s);
                const auto c=leaf*(s<0.f ? .81f : 1.07f);
                const auto inset=r.chance(.18f) ? glm::mix(edge,margin((t0+t1)*.5f,s),.43f) : edge;
                blade(v,a,inset,next,c*.87f);
                blade(v,a,b,next,c);
            }
            blade(v,a-.009f*side+.003f*up,a+.009f*side+.003f*up,b+.003f*up,{1.44f,1.94f,.99f});
        }
    }
    if (!flower) return;
    const V high(.11f,1.24f,.09f);
    plant::tube(v,-up*.05f,high,.012f,.004f,4,{Material::Leaves,green});
    for (int i=0;i<8;++i) {
        const auto f=radial(i*3.1f);
        const auto a=high-(8-i)*.043f*up;
        const auto p=a+up*.112f+f*(.175f-.014f*i);
        const auto w=glm::cross(f,up)*.033f;
        for (float s:{-1.f,1.f})
            blade(v,a,a+.06f*up+s*w,p,{.99f,.056f+.028f*i,.007f},Material::TrimPaint);
    }
}

inline void branch(Mesh& v,Rng& r) {
    const Brush old{Material::Bark,{1.51f,1.29f,.95f}};
    const Brush bark{Material::Bark,{.78f,.79f,.91f}};
    const V joint(-.062f,.054f,.034f), tip(.52f,.036f,-.062f);
    plant::tube(v,{-.5f,.014f,0},joint,.032f,.026f,6,old);
    plant::tube(v,joint,tip,.027f,.008f,5,bark);
    plant::tube(v,joint,{.28f,.135f,.214f},.018f,.004f,4,bark);
    plant::tube(v,{.118f,.092f,.12f},{.16f,.186f,.18f},.009f,.004f,4,old);
    plant::tube(v,{.204f,.048f,-.01f},{.32f,.11f,-.182f},.013f,.004f,4,bark);
    for (int i=0;i<4;++i) {
        const V at(-.304f+i*.052f,.05f,0);
        plant::blob(v,at,{.061f,.027f,.041f},0,.28f,r,at-.05f*up,
                    {Material::Leaves,{1.32f,1.42f,.46f}});
    }
}

inline void litter(Mesh& v,Rng& r) {
    const V a(-.085f,.053f,0),b(.092f,.043f,0);
    plant::tube(v,a,b,.033f,.016f,6,{Material::Bark,{.82f,.62f,.39f}});
    for (int i=0;i<34;++i) {
        const float t=i/34.f;
        const V n(0,std::cos(2.4f*i),std::sin(2.4f*i));
        const auto base=glm::mix(a,b,t);
        const auto side=glm::cross(n,V(1,0,0))*.016f;
        const auto scale=base+n*(.016f+.015f*(1.f-t));
        const auto tip=scale+V(.039f,0,0)+n*(.024f-.014f*t);
        const auto c=V(1.64f,1.24f,.88f)*r.uniform(.72f,1.28f);
        blade(v,base,scale+side,tip,c,Material::Bark);
        blade(v,base,scale-side,tip,c,Material::Bark);
    }
    for (int j=0;j<31;++j) {
        const auto dir=radial(r.uniform(0.f,6.283f));
        const auto w=.0038f*glm::cross(dir,up);
        const auto p=radial(2.39996f*j)*r.uniform(.06f,.31f)+.018f*up;
        blade(v,p-w,p+w,p+dir*r.uniform(.085f,.17f)+.014f*up,{1.98f,1.57f,.88f},Material::Bark);
    }
}

inline void bamboo(Mesh& v,Rng& r) {
    for (int i=0;i<5;++i) {
        const auto dir=radial(2.4f*i),axis=glm::cross(dir,up);
        const auto base=dir*r.uniform(.09f,.42f)-.055f*up;
        const auto stem=dir*r.uniform(.16f,.56f)+up*r.uniform(1.75f,3.54f);
        const V lime(.84f,1.12f,.42f);
        for (int k=0;k<6;++k) {
            const auto node=base+stem*(k/6.f);
            const auto end=base+stem*((k+1)/6.f);
            const float radius=.027f-.0026f*k;
            for (auto across:{dir,axis}) {
                const auto w=radius*across;
                blade(v,node-w,node+w,end-w,lime);
                blade(v,end-w,node+w,end+w,lime);
                blade(v,node-1.42f*w,node+1.42f*w,node+up*.041f,V(1.62f,1.47f,.72f));
            }
            if (k<2) continue;
            const auto fan=radial(1.92f*(k+i));
            for (int j=-2;j<=2;++j) {
                const auto tip=end+fan*r.uniform(.24f,.55f)+axis*(j*.122f)+up*r.uniform(-.24f,.23f);
                const auto wing=glm::normalize(glm::cross(tip-end,up))*.028f;
                const auto mid=glm::mix(end,tip,.45f)+.058f*up;
                blade(v,end,mid-wing,mid+wing,lime);
                blade(v,mid-wing,tip,mid+wing,lime);
            }
        }
    }
}

inline Mesh mesh(Model m) {
    Mesh v;
    Rng r(rng::hash(0x35a191u,int(m)));
    switch (m) {
    case Model::WoodGrass: sedge(v,r); break;
    case Model::Bracken: fern(v,r); break;
    case Model::Wildflower: blooms(v,r); break;
    case Model::Brushwood: branch(v,r); break;
    case Model::PineLitter: litter(v,r); break;
    case Model::ElephantEar: tropical(v,r,false); break;
    case Model::Heliconia: tropical(v,r,true); break;
    case Model::Bamboo: bamboo(v,r); break;
    default: break;
    }
    return v;
}

}

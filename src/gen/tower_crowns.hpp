#pragma once

#include "gen/interior.hpp"
#include "gen/office_roof.hpp"
#include "gen/tower_finish.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen::towers {
namespace skyline {

using V=glm::vec3;
constexpr Surface brass{Material::Aluminum,{.89f,.51f,.14f}};
constexpr Surface ivory{Material::Concrete,{.93f,.86f,.69f}};
constexpr Surface steel{Material::Aluminum,{.14f,.205f,.255f}};
constexpr Surface alloy{Material::Aluminum,{.84f,.88f,.92f}};
constexpr Surface blue{Material::Glass,{.12f,.38f,.54f}};
constexpr Surface copper{Material::StandingSeam,{.23f,.51f,.42f}};
constexpr Surface warm{Material::Lamp,{1.f,.72f,.32f}};

// Local coordinates start on top of the enclosed mechanical floor.
// The occupied roof below it has exactly the same solid volume as
// the interior's towerPlant, including the aisle beside the stair.
struct Cap {
    MeshBuilder& m;
    V origin;
    float w,d,h;
    int lod;

    void box(Surface s,V centre,V half,unsigned mask=kAllFaces) const {
        m.surface=s;
        m.box(origin+centre,half,mask);
    }

    void plate(Surface s,float y,float a,float b,float depth) const {
        box(s,{0,y,0},{a,depth*.5f,b});
    }

    void bar(Surface s,V a,V b,float gauge) const {
        const auto axis=glm::normalize(b-a);
        const auto across=std::abs(axis.y)>.9f ? V(1,0,0) : V(0,1,0);
        const auto u=glm::normalize(glm::cross(axis,across))*gauge;
        const auto v=glm::cross(axis,u);
        const auto corner=origin-(u+v)*.5f;
        m.surface=s;
        m.beam(corner+a,corner+b,u,v);
    }

    void panel(Surface s,V a,V b,V c,V e) const {
        const float u=glm::distance(a,b),v=glm::distance(a,e);
        m.surface=s;
        m.quad(origin+a,origin+b,origin+c,origin+e,{0,0},{u,0},{u,v},{0,v});
    }

    // Receding limestone fins frame the dark flutes on each tier.
    void deco() const {
        for (int k=0;k<3;++k) {
            const float s=.94f-.236f*k,a=w*s,b=d*s;
            const float bottom=h*.27f*k,top=bottom+h*.27f;
            box(ivory,{0,(bottom+top)*.5f,0},{a,.135f*h,b},kNoBottom);
            if (lod<2) plate(brass,top-.052f,a+.09f,b+.09f,.116f);
            if (lod>1) continue;
            for (const auto& face:footprintWalls({-a,-b},{a,b},bottom)) {
                auto f=face.frame;
                f.origin+=origin;
                const int n=lod ? 3 : 5;
                const float pitch=face.width/(n+1);
                for (int j=1;j<=n;++j) {
                    const float x=pitch*j;
                    m.surface=steel;
                    m.face(f,{{x-pitch*.26f,.08f},{x+pitch*.26f,h*.27f-.16f}},.012f);
                    if (lod) continue;
                    m.surface=brass;
                    m.block(f,{{x-.057f,.02f},{x+.057f,h*.27f+(j==3?.48f:.11f)}},0,.105f);
                }
            }
        }
        plate(steel,.86f*h,.27f*w,.27f*d,.10f*h);
        plate(brass,.92f*h,.29f*w,.29f*d,.035f*h);
        box(ivory,{0,.957f*h,0},{.138f*w,.033f*h,.138f*d},kNoBottom);
        box(brass,{0,.99f*h,0},{.073f*w,.01f*h,.073f*d},kNoBottom);
        if (!lod) for (float s:{-1.f,1.f})
            box(brass,{0,.96f*h,s*.138f*d},{.053f*w,.03f*h,.082f});
    }

    // A ribbon sweeps away from the straight spar, returning to it
    // above the last batten. Each section is closed along both edges.
    void sail() const {
        const int n=lod==0 ? 10 : lod==1 ? 6 : 3;
        const auto ring=[&](float t) {
            const float x=w*(-.88f+.44f*t),y=h*t;
            const float end=x+w*(.07f+1.52f*(1.f-t)*(1.f+1.35f*t));
            const float z=d*(.81f-.65f*t);
            return std::array<V,4>{{{x,y,z},{end,y,z},{end,y,-z},{x,y,-z}}};
        };
        auto a=ring(0);
        for (int i=1;i<=n;++i) {
            const auto b=ring(float(i)/n);
            for (int j=0;j<4;++j) {
                const int k=(j+1)%4;
                panel(j%2 ? alloy : blue,a[j],a[k],b[k],b[j]);
                if (lod<2) bar(alloy,a[j],b[j],.18f);
                if (lod==0 && j%2==0) {
                    const auto mid=glm::mix(a[j],a[k],.38f);
                    bar(alloy,mid,glm::mix(b[j],b[k],.38f),.085f);
                    if (i<n) bar(steel,b[j],b[k],.08f);
                }
            }
            a=b;
        }
        panel(alloy,a[0],a[1],a[2],a[3]);
        if (lod<2) {
            bar(alloy,{-w*.86f,0,0},{-w*.41f,h,0},.36f);
            bar(alloy,{.94f*w,0,0},{-.04f*w,.84f*h,0},.10f);
        }
    }

    // The upper arcade is open on all four sides. The arched reveals
    // and cap stones disappear before the silhouette does.
    void arcade() const {
        constexpr Surface ochre{Material::TrimPaint,{.84f,.475f,.235f}};
        constexpr Surface clay{Material::Shingles,{.66f,.245f,.12f}};
        const int tiers=h>8.f ? 2 : 1;
        for (int k=0;k<tiers;++k) {
            const float y=h*.53f*k,rise=h*(tiers==1 ? .66f : k==0 ? .4f : .26f);
            const float a=w*(k ? .51f : .89f),b=d*(k ? .51f : .89f);
            for (const auto& face:footprintWalls({-a,-b},{a,b},y)) {
                auto f=face.frame;
                f.origin+=origin;
                const int n=std::max(1,int(std::round(face.width/2.95f)));
                const float pitch=face.width/n;
                const float width=std::min(pitch*.72f,rise*1.1f);
                m.surface=ochre;
                for (int j=0;j<n;++j) {
                    const float x=pitch*(j+.5f);
                    const Rect outside{{pitch*j,0},{pitch*(j+1),rise}};
                    const Rect inside{{x-width*.5f,.08f},{x+width*.5f,rise-.21f}};
                    m.archedInset(f,outside,inside,lod ? 0.f : .24f,lod==0 ? 8 : lod==1 ? 4 : 2);
                    if (!lod) {
                        m.surface=ivory;
                        m.block(f,{{x-.13f,rise-.28f},{x+.13f,rise-.06f}},0,.085f);
                        m.surface=ochre;
                    }
                }
            }
            plate(ivory,y+rise,a+.15f,b+.15f,.21f);
            if (k+1<tiers) {
                for (const auto& wall:footprintWalls({-a,-b},{a,b},0)) {
                    const auto e=wall.frame.at(0,0),f=wall.frame.at(wall.width,0);
                    const V bottom(0,rise+.105f,0),top(0,.53f*h,0);
                    panel(clay,e+bottom,f+bottom,f*(.51f/.89f)+top,e*(.51f/.89f)+top);
                }
            } else {
                m.surface=clay;
                m.hipRoof({origin.x-a,origin.z-b},{origin.x+a,origin.z+b},
                          origin.y+y+rise+.105f,h-y-rise-.105f,.23f);
            }
        }
    }

    // Open lattice with alternate diagonals. The corner posts carry
    // both the top ring and the navigation lights.
    void truss() const {
        const int n=lod==0 ? 4 : lod==1 ? 3 : 1;
        const auto corner=[&](int side,int k) {
            const float t=float(k)/n,scale=.88f-.42f*t;
            return V((side==0 || side==3 ? -w : w)*scale,t*h*.955f,(side<2 ? d : -d)*scale);
        };
        for (int i=0;i<4;++i) {
            const int j=(i+1)%4;
            const auto peak=corner(i,n);
            bar(steel,corner(i,0),peak,.31f);
            for (int k=1;k<=n;++k) {
                bar(steel,corner(i,k),corner(j,k),k==n?.29f:.13f);
                const auto a=corner(i,k-1),b=corner(j,k-1);
                const Surface brace{Material::Aluminum,{.38f,.46f,.5f}};
                if (lod!=1 || k%2) bar(brace,a,corner(j,k),.155f);
                if (lod==0 || !(k%2)) bar(brace,b,corner(i,k),.155f);
            }
            if (!lod) box(warm,peak+V(0,.15f,0),{.13f,.095f,.13f});
        }
        plate(steel,.982f*h,.5f*w,.5f*d,.036f*h);
    }

    // The tips of the four hipped eaves turn up together at the
    // corners. Fold a narrow bronze soffit under the green metal skin.
    void pagoda() const {
        constexpr Surface bronze{Material::Aluminum,{.54f,.29f,.12f}};
        constexpr Surface red{Material::TrimPaint,{.46f,.135f,.075f}};
        const int n=lod==0 ? 8 : lod==1 ? 4 : 2;
        for (int k=0;k<3;++k) {
            const float a=w*(1.f-.16f*k),b=d*(1.f-.16f*k);
            const float y=h*(.12f+.29f*k),step=h*.145f;
            box(red,{0,y-h*.082f,0},{.53f*a,h*.082f,.53f*b},kNoBottom);
            for (const auto& wall:footprintWalls({-a,-b},{a,b},0)) {
                const auto at=[&](int i,float scale,float rise) {
                    const float t=float(i)/n,s=2.f*t-1.f;
                    auto p=wall.frame.at(wall.width*t,0)*scale;
                    p.y=y+step*(rise+.59f*s*s*s*s);
                    return p;
                };
                for (int i=0;i<n;++i) {
                    const auto p=at(i,1,0),q=at(i+1,1,0);
                    const auto lo=at(i,1,-.18f),hi=at(i+1,1,-.18f);
                    auto u=at(i,.4f,1),v=at(i+1,.4f,1);
                    u.y=v.y=y+step;
                    panel(copper,p,q,v,u);
                    panel(bronze,lo,hi,q,p);
                    if (lod<2) panel(steel,hi,lo,u-V(0,.11f,0),v-V(0,.11f,0));
                    if (!lod && i%2==0) bar(bronze,p,u,.066f);
                }
            }
            plate(bronze,y+step,.406f*a,.406f*b,.085f);
        }
        plate(red,.882f*h,w*.17f,d*.17f,.08f*h);
        plate(brass,.931f*h,w*.2f,d*.2f,.032f*h);
        box(brass,{0,.96f*h,0},{.125f,.04f*h,.125f});
    }

    void lantern() const {
        const int n=lod==0 ? 16 : lod==1 ? 12 : 8;
        const auto around=[&](int i) {
            const float angle=6.283185307f*i/n;
            return V(std::cos(angle),0,-std::sin(angle))*std::min(w,d);
        };
        for (int i=0;i<n;++i) {
            const auto a=around(i),b=around(i+1);
            const auto band=[&](Surface s,float low,float high,float r,float R) {
                const V bottom(0,h*low,0),top(0,h*high,0);
                panel(s,bottom+a*r,bottom+b*r,top+b*R,top+a*R);
                if (s.material!=Material::Lamp && (!lod || (lod==1 && low==.115f)))
                    bar(brass,bottom+a*r,top+a*R,.106f);
            };
            band(copper,0,.115f,1,.8f);
            band(blue,.115f,.52f,.8f,.8f);
            if (!lod) band(warm,.47f,.495f,.811f,.811f);
            band(copper,.52f,.59f,.8f,.94f);
            band(copper,.59f,.73f,.94f,.69f);
            band(copper,.73f,.82f,.69f,.25f);
            band(brass,.82f,1,.25f,0);
        }
    }

    // Parallel fins with opposing rakes, linked by a small sky bridge.
    void twins() const {
        for (float side:{-1.f,1.f}) {
            const auto at=[&](float i,float j,bool top) {
                const float y=top ? h*((side>0?.83f:.57f)+side*j*.17f) : 0.f;
                return V(w*(.56f*side+.234f*i),y,j*d*.91f);
            };
            for (float u:{-1.f,1.f}) {
                panel(blue,at(u,u,false),at(u,-u,false),at(u,-u,true),at(u,u,true));
                panel(steel,at(-u,u,false),at(u,u,false),at(u,u,true),at(-u,u,true));
                bar(alloy,at(u,u,true),at(u,-u,true),.21f);
                if (lod>1) continue;
                for (int j=-3;j<=3;j+=lod ? 2 : 1) {
                    const float t=j/3.f;
                    bar(alloy,at(u,t,false),at(u,t,true),.105f);
                }
            }
            panel(alloy,at(-1,1,true),at(1,1,true),at(1,-1,true),at(-1,-1,true));
        }
        plate(steel,h*.29f,.39f*w,.36f*d,h*.096f);
        if (!lod) plate(warm,h*.29f,.36f*w,.365f*d,.14f);
    }
};

// Dress the coping without narrowing the walkable deck. The outer
// face stays inside the wall, the inner edge over the parapet core.
// At middle distance only the outward profile needs to survive.
inline void rim(MeshBuilder& m,Footprint box,float y,Style style,Finish palette,int lod) {
    for (const auto& wall:footprintWalls(box.min,box.max,y)) {
        const auto& f=wall.frame;
        const float w=wall.width;
        const auto pier=[&](Surface s,float x0,float x1,float h) {
            m.surface=s;
            if (lod) m.face(f,{{x0,0},{x1,h}},-.035f);
            else m.block(f,{{x0,0},{x1,h}},-.29f,-.025f,kNoBottom);
        };
        const auto rail=[&](Surface s,float a,float low,float b,float high,float gauge=.12f) {
            m.surface=s;
            const auto start=f.at(a,low,-.02f),end=f.at(b,high,-.02f);
            if (lod) m.quad((start+end+f.up*gauge)*.5f,(end-start)*.5f,f.up*gauge*.5f);
            else m.beam(start,end,f.up*gauge,-f.out*.275f);
        };
        const auto trim=palette.trim,accent=palette.highlight;
        switch (style) {
            case Style::Deco:
                for (int k=0;k<(lod?2:3);++k) {
                    const float end=2.4f-.91f*k,start=k==2?.03f:end-.91f;
                    const float h=.43f*(k+1);
                    pier(palette.wall,start,end,h);
                    pier(palette.wall,w-end,w-start,h);
                    if (!lod || k) {
                        rail(accent,start,h,end,h);
                        rail(accent,w-end,h,w-start,h);
                    }
                }
                break;
            case Style::Sail: {
                const bool flip=std::abs(f.out.x)>.5f;
                const int n=lod ? 3 : 7;
                const auto rise=[&](float x) { return .14f+1.25f*(flip ? x*x : (1-x)*(1-x)); };
                for (int i=0;i<n;++i) {
                    const float a=float(i)/n,b=float(i+1)/n;
                    rail(accent,w*a,rise(a),w*b,rise(b));
                    pier(trim,w*a,w*a+.105f,rise(a));
                }
                pier(trim,w-.105f,w,rise(1));
                break;
            }
            case Style::Arcade:
                pier(trim,w*.23f,w*.77f,.24f);
                rail(accent,w*.22f,.24f,w*.5f,1.46f,.22f);
                rail(accent,w*.5f,1.46f,w*.78f,.24f,.22f);
                pier(trim,w*.48f,w*.52f,1.43f);
                break;
            case Style::Truss:
                for (int i=0;i<4;++i)
                    rail(i%2 ? accent : trim,w*.25f*i,i%2 ? .78f : 0.f,w*.25f*(i+1),i%2 ? 0.f : .78f);
                rail(steel,0,.79f,w,.79f,.18f);
                break;
            case Style::Pagoda:
                for (int i=0;i<4;++i) {
                    const float t=i*.5f-1,u=t+.5f;
                    rail(copper,w*.25f*i,.85f*t*t,w*.25f*(i+1),.85f*u*u,.24f);
                }
                pier(accent,0,.44f,1.22f);
                break;
            case Style::Lantern:
                rail(copper,0,0,w,0,.34f);
                for (int i=0;i<4;++i) pier(accent,w*i*.25f,w*i*.25f+.18f,.61f);
                break;
            case Style::Twins:
                pier(trim,.42f,w*.44f,.56f);
                pier(trim,w*.56f,w-.42f,.95f);
                rail(accent,.42f,.56f,w*.44f,.56f);
                rail(accent,w*.56f,.95f,w-.42f,.95f);
                break;
            default: break;
        }
    }
}

}

inline void roof(MeshBuilder& m,const HighRiseParams& p,const std::vector<HighRiseSection>& sections,
                 float y,int lod,Style style) {
    using namespace skyline;
    const auto top=sections.back().box;
    bool returning=false;
    const auto stair=towerStair(p,sections,returning);
    const auto wall=p.tower.wall.material==Material::Glass ? alloy : p.tower.wall;
    // The active interior mask cuts this deck at the stair landing.
    flatRoof(m,top,y,crownParapet(p.crown),wall,lod);
    const auto palette=finish(style);
    if (lod<2) {
        drawEntry(m,stair,y,returning,lod,&palette.wall);
        rim(m,top,y+crownParapet(p.crown)+.08f,style,palette,lod);
    }

    const auto plant=towerPlant(top,stair,y,p.crown);
    const auto half=(plant.max-plant.min)*.5f,c=(plant.max+plant.min)*.5f;
    const float flare=style==Style::Pagoda || style==Style::Sail ? 1.09f : 1.f;
    const Cap cap{m,{c.x,plant.max.y,c.z},half.x*flare,half.z*flare,p.crownHeight,lod};
    m.surface=palette.wall;
    m.box(c,half,kNoBottom);
    if (lod<2) {
        cap.plate(palette.trim,-.065f,half.x+.075f,half.z+.075f,.15f);
        for (float side:{-1.f,1.f}) {
            const float a=half.x*.72f;
            cap.box(steel,{0,-half.y,side*(half.z+.016f)},{a,1.14f,.02f});
            if (!lod) for (int j=-5;j<=5;++j)
                cap.box(alloy,{0,-half.y+j*.199f,side*(half.z+.057f)},{a,.029f,.054f});
        }
    }

    switch (style) {
        case Style::Deco: cap.deco(); break;
        case Style::Sail: cap.sail(); break;
        case Style::Arcade: cap.arcade(); break;
        case Style::Truss: cap.truss(); break;
        case Style::Pagoda: cap.pagoda(); break;
        case Style::Lantern: cap.lantern(); break;
        case Style::Twins: cap.twins(); break;
        case Style::Classic: break;
    }
}

}

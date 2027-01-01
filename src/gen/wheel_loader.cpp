#include "gen/wheel_loader.hpp"

#include "gen/loader_linkage.hpp"
#include "gen/steering_loop.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace gen::loader {

// Each machine belongs to the cell under its axles. The parked vehicle
// and its rigid body disappear together when the driver takes it.
void park(std::vector<Plant>& cars,const terrain::Quarry& site,grid::CellCoord cell) {
    for (bool pit:{false,true}) {
        const auto at=site.world(pit ? glm::dvec2(-13.,9.) : glm::dvec2(78.,-site.radius-48.));
        if (grid::cellAt(at.x,at.y)!=cell) continue;
        const auto local=glm::vec2(at-grid::cellOrigin(cell));
        const auto yaw=float(std::atan2(site.inward.x,site.inward.y));
        cars.push_back({spec.model,{local.x,float(pit ? site.floor() : site.top),local.y},
                        yaw,1.f,{.96f,.53f,.045f}});
    }
}

glm::mat4 steering(float steer) {
    const auto centre=cabin.seat+glm::vec3(0,.448f,.46f);
    const auto rim=glm::rotate(glm::translate(glm::mat4(1),centre),.65f,{1,0,0});
    return glm::rotate(rim,steer*kWheelLock,{0,0,1});
}

LinkFrames pose(float angle) {
    // The bucket is pinned to the boom. A levelling cylinder keeps
    // the lip horizontal near the ground and curls it back as it rises.
    using namespace link;
    LinkFrames f;
    const auto at=[](V p){return glm::translate(glm::mat4(1),p);};
    const auto pitch=[](float t){return glm::rotate(glm::mat4(1),t,V(1,0,0));};
    f[Boom]=at(pivot)*pitch(-angle)*at(-pivot);
    const auto moved=[&](Link i,V p){return V(f[i]*glm::vec4(p,1));};
    f[Scoop]=at(moved(Boom,pin))*pitch(-.13f*std::max(0.f,angle))*at(-pin);
    const auto ram=[&](Link barrel,Link rod,V base,V tip) {
        const V axis=tip-base;
        const auto frame=pitch(std::atan2(axis.z,axis.y));
        f[barrel]=at(base)*frame;
        f[rod]=at(tip)*frame;
    };
    const auto cross=moved(Boom,elbow);
    ram(Barrel,Rod,pump,cross);
    ram(TiltBarrel,TiltRod,cross,moved(Scoop,lug));
    return f;
}

LinkMeshes linkage(bool close) {
    LinkMeshes out;
    const auto part=[&](Link i){return quarry::Works{MeshBuilder(out[i]),close ? 0 : 1,false};};
    auto boom=part(Boom),scoop=part(Scoop),barrel=part(Barrel),rod=part(Rod);
    auto tilt=part(TiltBarrel),tip=part(TiltRod);
    link::boom(boom);
    link::scoop(scoop);
    for (float sign:{1.f,-1.f}) link::cylinder(barrel,rod,.433f*sign,1.17f);
    link::cylinder(tilt,tip,0,.998f);
    return out;
}

std::array<std::vector<glm::vec3>,3> hull(float bottom,float angle) {
    std::array<std::vector<glm::vec3>,3> parts;
    const auto layer=[&](int i,float y,float x,float rear,float front) {
        for (float side:{-x,x}) for (float z:{rear,front}) parts[i].push_back({side,y,z});
    };
    layer(0,bottom,1.56f,-2.16f,2.1f);
    layer(0,1.06f,1.63f,-2.67f,2.39f);
    layer(0,1.92f,1.18f,-2.47f,1.98f);
    layer(1,1.61f,1.05f,-.89f,.92f);
    layer(1,3.47f,1.01f,-.85f,.88f);
    layer(2,.544f,1.79f,3.5f,4.56f);
    layer(2,.91f,1.79f,3.14f,4.15f);
    layer(2,1.74f,1.78f,3.07f,3.39f);
    const auto transform=pose(angle)[Scoop];
    for (auto& v:parts[2]) v=transform*glm::vec4(v,1);
    return parts;
}

namespace {
using namespace quarry;
constexpr Surface paint{Material::CarPaint};
constexpr Surface seat{Material::Cloth,{.102f,.119f,.128f}};
constexpr Surface glass{Material::CarGlass,{.43f,.52f,.59f}};
constexpr Surface hot{Material::TrimPaint,{1.f,.28f,.018f}};

using link::axle;

// A rounded shoulder, bead, dished wheel and exposed hub give the
// industrial tyre thickness at oblique angles. Both sides are visible
// from the cab with the loader raised.
void tyre(Works& a,V p) {
    constexpr Surface rubber{Material::Rubber,{.184f,.182f,.173f}};
    constexpr std::array<glm::vec2,8> profile{{
        {.255f,.826f},{.307f,.797f},{.353f,.729f},{.366f,.598f},
        {.354f,.546f},{.365f,.526f},{.338f,.462f},{.328f,.421f}}};
    for (float sign:{-1.f,1.f}) for (int i=0;i<32;++i) {
        const auto point=[&](glm::vec2 pair,int j){
            const float t=sign*j*std::numbers::pi_v<float>/16.f;
            return p+V(sign*pair.x,pair.y*std::cos(t),pair.y*std::sin(t));
        };
        for (std::size_t k=1;k<profile.size();++k) {
            const auto v=profile[k-1],w=profile[k];
            a.m.surface=k<6 ? rubber : belt;
            a.m.quad(point(v,i),point(v,i+1),point(w,i+1),point(w,i),
                     {0,0},{.14f,0},{.14f,.1f},{0,.1f});
        }
    }
    axle(a,belt,p,.826f,.511f);
}

void rolling(Works& a,V p,float side) {
    constexpr Surface rim{Material::TrimPaint,{.84f,.427f,.039f}};
    if (a.close()) tyre(a,p);
    else axle(a,belt,p,spec.wheelR,spec.wheelHalfWidth*2.f);
    const auto outer=[&](float x){return p+V(side*x,0,0);};
    axle(a,rim,p,.469f,.716f);
    axle(a,gunmetal,outer(.361f),.377f,.019f);
    if (!a.close()) return;
    axle(a,rim,outer(.378f),.319f,.039f);
    axle(a,gunmetal,outer(.392f),.198f,.051f);
    axle(a,rim,outer(.425f),.154f,.056f);
    axle(a,steel,outer(.458f),.058f,.024f);
    for (int i=0;i<20;++i) {
        const float angle=i*std::numbers::pi_v<float>*.1f;
        const V radial(0,std::cos(angle),std::sin(angle));
        const V tangent(0,-radial.z,radial.y);
        if (!(i%2)) {
            axle(a,gunmetal,outer(.40f)+radial*.27f,.036f,.026f);
            axle(a,steel,outer(.416f)+radial*.27f,.024f,.024f);
        }
        // Wide chevron blocks wrap around the shoulders.
        for (float sign:{-1.f,1.f}) {
            const auto inner=p+radial*.849f+sign*V(.019f,0,0)-tangent*.061f;
            const auto edge=p+radial*.839f+sign*V(.308f,0,0)+tangent*.062f;
            const V u=tangent*.132f,v=radial*.095f;
            a.m.surface={Material::Rubber,{.152f,.149f,.145f}};
            a.m.beam(inner-u*.5f-v*.5f,edge-u*.5f-v*.5f,u,v);
            a.m.beam(edge-u*.5f-v*.5f,edge-u*.5f-v*1.65f+V(.066f*sign,0,0),u,v);
        }
    }
}

void fender(Works& a,float side,bool front) {
    const float z=spec.wheelbase*(front ? .5f : -.5f);
    const int steps=a.close() ? 9 : 4;
    const auto rim=[&](int i) {
        const float t=glm::mix(-.795f,.64f,float(i)/steps);
        return V(side*1.294f,.9f+1.084f*std::cos(t),z+1.084f*std::sin(t)*(front ? -1.f : 1.f));
    };
    for (int i=0;i<steps;++i) {
        // Overlap the rolled sheet ends at the outside of the bend.
        const V along=glm::normalize(rim(i+1)-rim(i));
        const V begin=rim(i)-along*.017f,end=rim(i+1)+along*.017f;
        a.bar(front ? gunmetal : paint,begin,end,.447f,.033f);
        if (!a.close()) continue;
        const V lip(.431f*side,-.04f,0);
        a.bar(gunmetal,begin+lip,end+lip,.026f,.069f);
    }
    if (a.close()) {
        const auto p=rim(front ? steps : 0);
        a.box(belt,p+V(0,-.238f,0),{.416f,.241f,.021f});
    }
}

void engine(Works& a) {
    a.box(paint,{0,1.111f,-.17f},{.934f,.441f,2.343f});
    a.box(gunmetal,{0,.989f,-2.521f},{1.312f,.343f,.164f});
    link::plate(a,paint,0,.993f,{{-2.49f,1.27f},{-2.49f,2.073f},{-2.27f,2.302f},
                                 {-1.311f,2.406f},{-.93f,2.335f},{-.93f,1.27f}});
    axle(a,gunmetal,link::pivot,.162f,1.78f);
    a.box(gunmetal,{0,1.752f,-2.492f},{.804f,.358f,.064f});
    a.drum(gunmetal,{-.758f,2.06f,-1.274f},.115f,1.26f);
    for (float s:{-1.f,1.f}) {
        fender(a,s,true);
        fender(a,s,false);
        a.box(oxide,{s*1.015f,1.286f,-2.69f},{.171f,.086f,.056f});
        a.box(steel,{s*1.143f,1.408f,0},{.231f,.064f,.515f});
        if (!a.close()) continue;
        for (int i=0;i<3;++i) {
            const float y=.435f+.319f*i;
            a.box(gunmetal,{s*1.331f,y,.03f},{.145f,.04f,.346f});
            for (float z:{-.278f,.328f})
                a.box(steel,{s*1.322f,y+.159f,z},{.031f,.16f,.034f});
        }
        link::plate(a,gunmetal,s*.995f,.021f,{{-2.35f,1.974f},{-2.28f,2.192f},
                                             {-1.21f,2.31f},{-1.11f,2.028f}});
        for (int i=0;i<12;++i) {
            const V p(s*1.028f,2.015f+.005f*i,-2.24f+i*.093f);
            a.bar(steel,p,p+V(0,.15f+.0035f*i,.026f),.008f,.009f);
        }
        for (int i=0;i<5;++i) a.box(i%2 ? gunmetal : paint,{s*(.22f+.134f*i),1.f,-2.692f},{.067f,.113f,.018f});
    }
    if (!a.close()) return;
    for (int i=0;i<8;++i) a.box(steel,{0,1.46f+.083f*i,-2.558f},{.739f,.012f,.026f});
    a.drum(steel,{-.758f,3.285f,-1.274f},.142f,.063f);
    a.drum(gunmetal,{.624f,2.125f,-1.737f},.14f,.478f);
    a.drum(steel,{.624f,2.57f,-1.737f},.202f,.088f);
}

void door(Works& a,float s) {
    const auto x=.98f*s;
    a.box(gunmetal,{x,1.864f,.11f},{.046f,.262f,.588f});
    link::plate(a,paint,1.024f*s,.016f,{{-.473f,1.621f},{-.473f,2.07f},{.254f,2.069f},
                                       {.671f,1.747f},{.671f,1.621f}});
    a.box(gunmetal,{x,3.229f,.11f},{.048f,.047f,.604f});
    for (float z:{-.439f,.666f}) a.box(gunmetal,{x,2.653f,z},{.039f,.566f,.041f});
    a.box(a.close() ? glass : smoked,{x,2.651f,.112f},{.012f,.552f,.531f});
    if (a.close()) a.box(steel,{s*1.038f,2.027f,-.282f},{.038f,.032f,.117f});
}

void cab(Works& a) {
    a.box(gunmetal,{0,1.525f,0},{1.024f,.046f,.891f});
    link::plate(a,gunmetal,0,1.063f,{{-.943f,3.239f},{-.967f,3.39f},{1.032f,3.39f},{.986f,3.234f}});
    link::plate(a,paint,0,1.076f,{{-.959f,3.36f},{-.862f,3.492f},{.747f,3.485f},
                                   {1.073f,3.409f},{1.073f,3.361f}});
    a.box(paint,{0,1.846f,.834f},{.944f,.293f,.079f});
    a.box(gunmetal,{0,1.907f,-.811f},{.95f,.396f,.087f});
    a.bar(a.close() ? glass : smoked,{0,2.117f,.823f},{0,3.275f,.973f},.951f,.011f);
    a.box(a.close() ? glass : smoked,{0,2.773f,-.836f},{.955f,.522f,.012f});
    a.drum(gunmetal,{0,3.45f,0},.142f,.108f);
    a.drum(hot,{0,3.553f,0},.116f,.184f);
    for (float s:{-1.f,1.f}) {
        a.box(gunmetal,{s*.968f,2.411f,-.668f},{.076f,.864f,.147f});
        link::plate(a,gunmetal,s*.946f,.067f,{{.663f,1.53f},{.836f,1.53f},{1.008f,3.27f},{.661f,3.27f}});
        const auto lamp=workLamp*V(s,1,1);
        a.box(gunmetal,lamp,{.193f,.096f,.096f});
        for (float k:{-1.f,1.f})
            a.box({Material::Lamp,{1.14f,1.08f,.96f}},lamp+V(.09f*k,0,.096f),{.078f,.057f,.014f});
        if (!a.close()) continue;
        a.bar(gunmetal,{s*.978f,3.136f,.794f},{s*1.33f,3.139f,.876f},.027f,.032f);
        a.box(gunmetal,{s*1.329f,2.982f,.876f},{.105f,.177f,.047f});
        a.box(steel,{s*1.33f,2.982f,.832f},{.087f,.151f,.011f});
        // Raised grab rails frame the boarding steps.
        for (float z:{-.55f,.579f}) {
            const V base(s*1.283f,1.441f,z);
            const V bend(s*1.283f,2.327f,z);
            const V end(s*1.025f,2.634f,z);
            a.bar(paint,base,bend,.023f,.024f);
            a.bar(paint,bend,end,.023f,.024f);
            a.drum(gunmetal,base,.043f,.108f);
        }
    }
    if (!a.close()) return;
    a.bar(belt,{-.58f,2.169f,.866f},{-.108f,2.619f,.926f},.014f,.017f);
    a.bar(belt,{-.223f,2.233f,.879f},{.017f,3.02f,.982f},.018f,.015f);
    a.box(gunmetal,{0,1.773f,-.21f},{.221f,.207f,.229f});
    a.box(seat,{0,1.979f,-.229f},{.283f,.063f,.266f});
    a.box(seat,{0,2.283f,-.452f},{.28f,.297f,.069f});
    a.box(gunmetal,{0,2.16f,.687f},{.822f,.139f,.139f});
    a.bar(gunmetal,{0,2.02f,.555f},V(steering(0)[3]),.049f,.052f);
    for (int i=0;i<7;++i) a.box(i==1 ? hot : steel,{.102f*i-.304f,2.23f,.544f},{.033f,.02f,.011f});
    a.box(gunmetal,{-.458f,1.851f,-.122f},{.128f,.281f,.269f});
    a.bar(steel,{-.456f,2.13f,-.046f},{-.449f,2.358f,.063f},.022f,.023f);
    a.box(belt,{-.449f,2.356f,.064f},{.041f,.062f,.052f});
}
}

std::vector<Vertex> wheel() {
    std::vector<Vertex> out;
    quarry::Works a{MeshBuilder(out),0,false};
    rolling(a,{},1);
    return out;
}

CarParts parts(bool parked,bool close) {
    CarParts out;
    const int lod=close ? 0 : 1;
    quarry::Works a{MeshBuilder(out.body),lod,false};
    engine(a);
    cab(a);
    if (parked) {
        const auto frames=pose(0.f);
        const auto meshes=linkage(close);
        for (int i=0;i<LinkCount;++i) for (auto v:meshes[i]) {
            v.pos=frames[i]*glm::vec4(v.pos,1);
            v.normal=glm::mat3(frames[i])*v.normal;
            out.body.push_back(v);
        }
    }
    for (int i:{0,1}) {
        const float s=i ? -1.f : 1.f;
        quarry::Works panel{MeshBuilder(parked ? out.body : out.doors[i]),lod,false};
        door(panel,s);
        if (parked) for (float z:{-.5f,.5f})
            rolling(a,{spec.track*s,spec.wheelR,spec.wheelbase*z},s);
    }
    if (close) {
        MeshBuilder m(out.steering);
        m.surface=quarry::belt;
        car_detail::steeringLoop(m,kSteeringRim,.016f,24);
        m.box({0,0,.005f},{.186f,.018f,.017f});
        m.box({0,-.091f,.004f},{.019f,.092f,.018f});
        m.surface=quarry::gunmetal;
        m.box({0,0,0},{.056f,.048f,.032f});
        if (parked) {
            const auto frame=steering(0);
            for (auto v:out.steering) {
                v.pos=frame*glm::vec4(v.pos,1);
                v.normal=glm::mat3(frame)*v.normal;
                out.body.push_back(v);
            }
            out.steering.clear();
        }
    }
    return out;
}

}

#include "gen/wheel_loader.hpp"

#include "gen/quarry_works.hpp"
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

std::array<std::vector<glm::vec3>,3> hull(float bottom) {
    std::array<std::vector<glm::vec3>,3> parts;
    const auto layer=[&](int i,float y,float x,float rear,float front) {
        for (float side:{-x,x}) for (float z:{rear,front}) parts[i].push_back({side,y,z});
    };
    layer(0,bottom,1.56f,-2.16f,2.1f);
    layer(0,1.06f,1.63f,-2.67f,2.39f);
    layer(0,1.92f,1.18f,-2.47f,1.98f);
    layer(1,1.61f,1.05f,-.89f,.92f);
    layer(1,3.47f,1.01f,-.85f,.88f);
    // Keep the scoop raised in its travel position, with ground clearance
    // over the grade break between the quarry floor and the ramp.
    layer(2,.57f,1.79f,3.2f,4.55f);
    layer(2,1.74f,1.75f,3.03f,3.36f);
    return parts;
}

namespace {
using namespace quarry;
constexpr Surface paint{Material::CarPaint};
constexpr Surface seat{Material::Cloth,{.102f,.119f,.128f}};
constexpr Surface glass{Material::CarGlass,{.43f,.52f,.59f}};
constexpr Surface hot{Material::TrimPaint,{1.f,.28f,.018f}};

void axle(Works& a,Surface s,V at,float r,float width) {
    const auto begin=a.m.size();
    a.drum(s,{0,-width*.5f,0},r,width);
    for (auto k=begin;k<a.m.size();++k) {
        auto& v=a.m.vertices()[k];
        const auto axis=[](V p){return V(p.y,p.x,-p.z);};
        v.pos=axis(v.pos)+at;
        v.normal=axis(v.normal);
    }
}

void rolling(Works& a,V p,float side) {
    constexpr float w=spec.wheelHalfWidth;
    axle(a,belt,p,a.close() ? .852f : spec.wheelR,w*2.f);
    axle(a,paint,p,.496f,.725f);
    const auto outer=[&](float x){return p+V(side*x,0,0);};
    axle(a,gunmetal,outer(.37f),.34f,.074f);
    if (!a.close()) return;
    axle(a,paint,outer(.417f),.218f,.097f);
    axle(a,steel,outer(.462f),.094f,.04f);
    for (int i=0;i<20;++i) {
        const float angle=i*std::numbers::pi_v<float>*.1f;
        const V radial(0,std::cos(angle),std::sin(angle));
        const V tangent(0,-radial.z,radial.y);
        if (!(i%2)) axle(a,steel,outer(.414f)+radial*.28f,.034f,.041f);
        // Herringbone tread casts its own shadow as the wheel turns.
        for (float sign:{-1.f,1.f}) {
            const auto inner=p+radial*.863f+sign*V(.017f,0,0)-tangent*.061f;
            const auto edge=p+radial*.863f+sign*V(.359f,0,0)+tangent*.062f;
            const V u=tangent*.068f,v=radial*.061f*sign;
            a.m.surface=belt;
            a.m.beam(inner-u*.5f-v*.5f,edge-u*.5f-v*.5f,u,v);
        }
    }
}

void bucket(Works& a) {
    a.box(gunmetal,{0,1.115f,3.17f},{1.78f,.561f,.108f});
    a.box(steel,{0,.617f,3.735f},{1.798f,.071f,.636f});
    a.box(gunmetal,{0,1.7f,3.15f},{1.81f,.068f,.152f});
    for (float s:{-1.f,1.f}) {
        a.bar(paint,{.692f*s,1.85f,.73f},{.692f*s,1.99f,1.85f},.137f,.222f);
        a.bar(paint,{.692f*s,1.97f,1.78f},{.692f*s,.998f,3.146f},.144f,.186f);
        a.box(gunmetal,{1.738f*s,.895f,3.665f},{.063f,.258f,.58f});
        a.bar(gunmetal,{1.738f*s,1.59f,3.19f},{1.738f*s,1.079f,4.18f},.067f,.086f);
        if (!a.close()) continue;
        for (V pivot: {V(.692f*s,1.87f,.82f),V(.692f*s,1.95f,1.83f),V(.692f*s,1.04f,3.04f)}) {
            axle(a,gunmetal,pivot,.155f,.341f);
            axle(a,steel,pivot,.083f,.386f);
        }
        const V pump(.418f*s,1.06f,.56f),joint(.418f*s,1.91f,1.8f);
        a.bar(gunmetal,pump,glm::mix(pump,joint,.62f),.108f,.109f);
        a.bar(steel,glm::mix(pump,joint,.59f),joint,.054f,.055f);
        axle(a,gunmetal,joint,.118f,.328f);
        a.box(paint,{s*.71f,1.26f,3.014f},{.163f,.384f,.079f});
    }
    if (a.close()) for (int i=-4;i<=4;++i)
        a.bar(gunmetal,{.39f*i,.613f,4.235f},{.39f*i,.582f,4.57f},.097f,.056f);
}

void engine(Works& a) {
    a.box(paint,{0,1.111f,-.17f},{.934f,.441f,2.343f});
    a.box(gunmetal,{0,.989f,-2.521f},{1.312f,.343f,.164f});
    a.box(paint,{0,1.712f,-1.682f},{.993f,.458f,.786f});
    a.box(gunmetal,{0,1.752f,-2.492f},{.804f,.358f,.064f});
    a.drum(gunmetal,{-.758f,2.06f,-1.274f},.115f,1.26f);
    for (float s:{-1.f,1.f}) {
        a.box(paint,{s*1.217f,1.941f,-1.68f},{.492f,.072f,.811f});
        a.box(oxide,{s*1.015f,1.286f,-2.69f},{.171f,.086f,.056f});
        a.box(steel,{s*1.143f,1.408f,0},{.231f,.064f,.515f});
        if (!a.close()) continue;
        for (int i=0;i<3;++i) {
            const float y=.435f+.319f*i;
            a.box(gunmetal,{s*1.331f,y,.03f},{.145f,.04f,.346f});
            for (float z:{-.278f,.328f})
                a.box(steel,{s*1.322f,y+.159f,z},{.031f,.16f,.034f});
        }
        for (int i=0;i<6;++i) a.box(gunmetal,{s*.994f,2.064f,-1.94f+i*.108f},{.017f,.068f,.025f});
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
    a.box(paint,{x,1.864f,.11f},{.046f,.262f,.588f});
    a.box(gunmetal,{x,3.229f,.11f},{.048f,.047f,.604f});
    for (float z:{-.439f,.666f}) a.box(gunmetal,{x,2.653f,z},{.039f,.566f,.041f});
    a.box(a.close() ? glass : smoked,{x,2.651f,.112f},{.012f,.552f,.531f});
    if (a.close()) a.box(steel,{s*1.038f,2.027f,-.282f},{.038f,.032f,.117f});
}

void cab(Works& a) {
    a.box(gunmetal,{0,1.525f,0},{1.024f,.046f,.891f});
    a.box(paint,{0,3.375f,0},{1.072f,.105f,.977f});
    a.box(paint,{0,1.846f,.834f},{.944f,.293f,.079f});
    a.box(gunmetal,{0,1.907f,-.811f},{.95f,.396f,.087f});
    a.box(a.close() ? glass : smoked,{0,2.694f,.848f},{.957f,.583f,.012f});
    a.box(a.close() ? glass : smoked,{0,2.773f,-.836f},{.955f,.522f,.012f});
    a.drum(gunmetal,{0,3.45f,0},.142f,.108f);
    a.drum(hot,{0,3.553f,0},.116f,.184f);
    for (float s:{-1.f,1.f}) {
        a.box(paint,{s*.968f,2.411f,-.668f},{.076f,.864f,.147f});
        a.box(gunmetal,{s*.946f,2.387f,.788f},{.071f,.886f,.082f});
        a.box({Material::Lamp,{1.14f,1.08f,.96f}},workLamp*V(s,1,1),{.156f,.063f,.048f});
        if (!a.close()) continue;
        a.bar(gunmetal,{s*.978f,3.136f,.794f},{s*1.33f,3.139f,.876f},.027f,.032f);
        a.box(gunmetal,{s*1.329f,2.982f,.876f},{.105f,.177f,.047f});
        a.box(steel,{s*1.33f,2.982f,.832f},{.087f,.151f,.011f});
        a.bar(steel,{s*1.067f,1.46f,-.654f},{s*1.067f,2.725f,-.654f},.03f,.031f);
    }
    if (!a.close()) return;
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
    bucket(a);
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

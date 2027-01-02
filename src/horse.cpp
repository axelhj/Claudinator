#include "horse.hpp"
#include "gen/road_mesh.hpp"
#include "gen/square.hpp"
#include "province_survey.hpp"
#include "rng.hpp"

#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace horse {
namespace {
using Point=glm::dvec2;
using V=glm::vec3;
using M=glm::mat4;
constexpr double tau=2.*std::numbers::pi;
constexpr V xAxis(1,0,0),yAxis(0,1,0),zAxis(0,0,1);
Point sideways(Point f) { return {f.y,-f.x}; }

Trail outskirts(const town::Plan& plan) {
    const auto origin=plan.startCentre();
    const auto& layout=plan.metro();
    double radius=1800.;
    for (const auto& m:layout.metros())
        if (m.town==plan.starterTown()) radius=std::max(radius,m.radius);

    // Score whole loops, so the far end of a circuit doesn't take a
    // kilometre-tall animal back into the skyline or across a bay.
    Trail best;
    double bestScore=1e30;
    const auto start=Rng(rng::hash(plan.seed(),0x484f5253)).uniform(0.f,6.28f);
    for (int k=0;k<36;++k) {
        const double a=start+k*2.39996323;
        const Point out(std::sin(a),std::cos(a)),across=sideways(out);
        double reach=radius+2250.;
        while (reach<radius+8500. && layout.tile(town::layoutAt(origin+out*(reach-1650.)))) reach+=650.;
        const Trail candidate{origin+reach*out,across,out,{1680.,1120.},true};
        double hi=-1.e6,lo=1.e6,score=(reach-radius)*.03;
        for (const auto& t:plan.towns()) {
            if (glm::distance(t.centre,candidate.centre)<(t.city ? 3700. : 2400.)) score+=9000.;
        }
        for (int j=0;j<36 && score<bestScore;++j) {
            const auto p=candidate.point(j/36.);
            if (layout.tile(town::layoutAt(p)) || plan.waterReserved(p,210.) ||
                plan.island().shore(p)<400. || plan.onAirfield(p,500.)) score+=10000.;
            const double h=plan.island().ground(p);
            hi=std::max(hi,h);
            lo=std::min(lo,h);
        }
        score+=hi-lo;
        if (score<bestScore) { best=candidate; bestScore=score; }
    }
    return best;
}

M translate(V p) { return glm::translate(M(1),p); }
M pivot(V p,V axis,float angle) {
    return glm::rotate(translate(p),angle,axis)*translate(-p);
}
// Map the bind segment onto the planted foot or swinging knee, preserving
// girth. Joint blends on the mesh keep the pastern and hock continuous.
M segment(V a,V b,V p,V q) {
    const V d=glm::normalize(b-a),e=glm::normalize(q-p);
    const auto rotation=glm::mat4_cast(glm::normalize(glm::quat(1.f+glm::dot(d,e),glm::cross(d,e))));
    const auto stretch=glm::mat3(1)+(glm::distance(q,p)/glm::distance(b,a)-1.f)*glm::outerProduct(d,d);
    return translate(p)*rotation*M(stretch)*translate(-a);
}
}

Pair::Pair(const town::Plan& world) : plan(world) {
    if (!plan.frame().home() || plan.showcase()!=town::Showcase::None || plan.towns().empty() ||
        !town::province::hostsStarter(plan.frame(),plan.startCentre())) return;
    const town::Plot* square=nullptr;
    for (const auto& p:plan.plots()) if (p.square && (!square ||
        glm::distance(p.centre,plan.startCentre())<glm::distance(square->centre,plan.startCentre()))) square=&p;
    if (square) {
        const auto layout=gen::squareLayout(*square);
        const auto across=std::min(layout.rowX-4.,layout.pitches.empty() ? 17. : 15.65);
        const auto length=square->size.y*.5-5.;
        trails[0]={square->centre,square->right(),square->front,{std::max(across,3.),std::max(length,4.)},false};
    }
    trails[1]=outskirts(plan);
}

bool Trail::visible(glm::dvec3 eye) const {
    return radii.x>0. && glm::distance(centre,Point(eye.x,eye.z))<(giant ? 54000. : 1400.);
}

Point Trail::point(double phase) const {
    const double a=tau*phase;
    // A broad curve between the market stalls and the planted beds.
    const double x=giant ? std::sin(a)+.11*std::sin(2*a) : (std::sin(a)+.076*std::sin(3*a))/.924;
    const double z=giant ? std::cos(a)-.17*std::sin(2*a)+.08*std::sin(3*a) : (std::cos(a)-.076*std::cos(3*a))/.924;
    return centre+x*radii.x*right+z*radii.y*front;
}

Pose Trail::pose(const town::Plan& plan,double seconds) const {
    const double scale=size()/height;
    const double lap=seconds/period();
    const double phase=lap+.022*std::sin(3*tau*lap)+.009*std::sin(5*tau*lap);
    const auto heading=[&](double u){return glm::normalize(point(u+.0003)-point(u-.0003));};
    const auto f=heading(phase),r=sideways(f),p=point(phase);
    const auto floor=[&](Point q){
        return giant ? plan.island().ground(q) : gen::roadHeight(plan.island(),q)+gen::kKerbHeight+.01;
    };
    const double ground=floor(p);
    Pose pose{{p.x,ground,p.y},f,{}};
    const M world=glm::scale(glm::rotate(M(1),float(std::atan2(f.x,f.y)),yAxis),V(float(scale)));
    const auto steps=std::max(5.,std::round(std::numbers::pi*(radii.x+radii.y)/(scale*1.35)));
    const double gait=phase*steps+.145;
    const float beat=float(tau*std::remainder(gait,1.));
    const float sway=float(std::remainder(tau*seconds/(giant ? 37. : 6.3),tau));
    const M barrel=translate({.021f*std::sin(beat),.014f*std::cos(2*beat),0})*
                   pivot({0,1.18f,0},zAxis,.019f*std::sin(beat+.3f));
    auto& m=pose.joints;
    m[Barrel]=world*barrel;
    m[Neck]=m[Barrel]*pivot({0,1.49f,.65f},xAxis,.038f*std::sin(2*beat))*
            pivot({0,1.44f,.67f},yAxis,.058f*std::sin(sway));
    m[Head]=m[Neck]*pivot({0,1.97f,1.22f},xAxis,.057f*std::cos(2*beat-.3f))*
            pivot({0,1.97f,1.22f},yAxis,.135f*std::sin(sway*.85f));
    m[Tail]=m[Barrel]*pivot({0,1.51f,-.94f},zAxis,.21f*std::sin(sway+.2f))*
            pivot({0,1.51f,-.94f},xAxis,.053f*std::sin(beat));
    m[Switch]=m[Tail]*pivot({0,.91f,-1.23f},zAxis,.28f*std::sin(sway-.8f));

    // Each foot holds a world-space contact for 62% of its stride. Landing
    // points follow the bend, including the longer stride on the outside.
    for (int i=0;i<4;++i) {
        const V a=hip(i),b=knee(i),c=fetlock(i);
        const double t=glm::fract(gait-(i%2)*.5-(i<2 ? .25 : 0.));
        const double u=glm::smoothstep(.62,1.,t);
        const float lift=float(std::sin(std::numbers::pi*glm::clamp((t-.62)/.38,0.,1.)));
        const auto contact=[&](double step){
            const auto at=phase+(.31-t+step)/steps;
            const auto dir=heading(at);
            return point(at)+scale*(sideways(dir)*double(c.x)+dir*double(c.z));
        };
        const auto foot=glm::mix(contact(0.),contact(1.),u);
        const auto offset=(foot-p)/scale;
        const V end(float(glm::dot(offset,r)),c.y+float((floor(foot)-ground)/scale)+.164f*lift,float(glm::dot(offset,f)));
        const V shoulder=V(barrel*glm::vec4(a,1));
        const V joint=b+.52f*(end-c)+.48f*(shoulder-a)+V(0,.034f*lift,(i<2 ? .142f : -.055f)*lift);
        m[Leg+3*i]=world*segment(a,b,shoulder,joint);
        m[Leg+3*i+1]=world*segment(b,c,joint,end);
        m[Leg+3*i+2]=world*translate(end-c)*pivot(c,xAxis,.29f*lift);
    }
    return pose;
}
}

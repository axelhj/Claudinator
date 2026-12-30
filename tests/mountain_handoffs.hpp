#pragma once

#include "gen/colliders.hpp"
#include "gen/road_parts.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/viaduct.hpp"
#include "mountain_grade.hpp"
#include "shared_plan.hpp"
#include "vehicle.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

namespace pass_test {
using P=glm::dvec2;
using V=glm::dvec3;

struct Route {
    const town::Road& road;
    std::vector<double> arc{0.};

    explicit Route(const town::Road& r):road(r) {
        for (std::size_t k=1;k<r.pts.size();++k) arc.push_back(arc.back()+glm::distance(r.pts[k],r.pts[k-1]));
    }
    P at(double s,double lane=0.) const {
        const auto i=std::clamp(std::size_t(std::upper_bound(arc.begin(),arc.end(),s)-arc.begin()),
                                std::size_t(1),arc.size()-1);
        const double t=s-arc[i-1],len=arc[i]-arc[i-1];
        const auto side=gen::roadparts::roadSides(road,i-1,len).at(t);
        return glm::mix(road.pts[i-1],road.pts[i],t/len)+glm::normalize(side)*lane;
    }
    double height(double s) const {
        return road.gradeAt(s)+gen::roadparts::liftOf(road.kind)+town::kLayerLift*road.layer;
    }
};

template<class Visit>
void cells(P p,double radius,Visit visit) {
    const auto lo=grid::cellAt(p.x-radius,p.y-radius),hi=grid::cellAt(p.x+radius,p.y+radius);
    for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) visit(grid::CellCoord{x,z});
}

struct Face {
    V a,b,c;
    double ray(V p,V d) const {
        const auto e=b-a,f=c-a,x=glm::cross(d,f),k=p-a;
        const double det=glm::dot(e,x);
        if (std::abs(det)<1.e-10) return 1.e7;
        const double u=glm::dot(k,x)/det;
        if (u<-.00001 || u>1.00001) return 1.e7;
        const auto y=glm::cross(k,e);
        const double v=glm::dot(d,y)/det;
        if (v<-.00001 || u+v>1.00001) return 1.e7;
        return glm::dot(f,y)/det;
    }
    bool intersects(V p,V d,double width) const {
        return std::abs(ray(p,d)-width)<.23;
    }
};
}

TEST_CASE("mountain roads: abutments close the deepest opening to the visible hillside on both ends") {
    using namespace pass_test;
    const auto& plan=plan42();
    const auto& net=plan.roads();
    gen::TerrainProbe terrain(plan.island());
    struct Edge { P centre{},normal{}; double top=0.,gap=0.,half=0.; } worst[2];
    for (std::size_t id=0;id<net.roads.size();++id) {
        const auto& r=net.roads[id];
        if (!town::engineeredPass(r)) continue;
        const Route path(r);
        for (const auto& deck:net.viaducts) {
            if (deck.road!=id) continue;
            for (int i:{0,1}) {
                const double s=i ? deck.s1 : deck.s0;
                for (double side:{-1.,1.}) {
                    const auto centre=path.at(s),normal=path.at(s,side)-centre;
                    const double h=path.height(s);
                    const double gap=h-terrain.height(centre+normal*r.width*.5);
                    if (gap>worst[i].gap) worst[i]={centre,normal,h,gap,r.width*.5};
                }
            }
        }
    }
    for (const auto& end:worst) {
        CAPTURE(end.gap);
        REQUIRE(end.gap>town::kDeckDepth);
        for (int lod:{0,1,2}) {
            CAPTURE(lod);
            std::vector<Face> walls;
            cells(end.centre,14.,[&](grid::CellCoord cell) {
                std::vector<Vertex> mesh;
                // The approach face carries the top edge up to the
                // joint. The slab and seated abutment take over there.
                gen::addRoads(mesh,plan,cell,lod,false);
                gen::addViaducts(mesh,plan,cell,lod);
                const auto local=end.centre-grid::cellOrigin(cell);
                const V origin(local.x,end.top,local.y);
                for (std::size_t k=0;k+2<mesh.size();k+=3) {
                    if (mesh[k].material!=unsigned(Material::Concrete)) continue;
                    const auto a=V(mesh[k].pos)-origin;
                    if (glm::length(a)<12.) walls.push_back({a,V(mesh[k+1].pos)-origin,V(mesh[k+2].pos)-origin});
                }
            });
            const auto across=V(end.normal.x,0.,end.normal.y);
            const auto along=V(end.normal.y,0.,-end.normal.x);
            for (double x:{-.2,0.,.2}) for (double h=.16;h<end.gap-.2;h+=.1) {
                CAPTURE(h);
                CAPTURE(x);
                const auto p=along*x-V(0.,h,0.);
                CHECK(std::any_of(walls.begin(),walls.end(),[&](const auto& f){return f.intersects(p,across,end.half);}));
            }
        }
    }
}

TEST_CASE("mountain roads: the car keeps ground contact over the first and final bridge approaches") {
    using namespace pass_test;
    const auto& plan=plan42();
    const auto& net=plan.roads();
    const auto first=std::find_if(net.viaducts.begin(),net.viaducts.end(),[&](const auto& v){
        return town::engineeredPass(net.roads[v.road]);
    });
    REQUIRE(first!=net.viaducts.end());
    const Route path(net.roads[first->road]);
    double start=first->s0,end=first->s1;
    for (const auto& v:net.viaducts) if (v.road==first->road) {
        start=std::min(start,v.s0);
        end=std::max(end,v.s1);
    }
    REQUIRE(start>35.);
    REQUIRE(end<path.arc.back()-35.);
    for (double station:{start,end}) {
        CAPTURE(station);
        phys::World world;
        cells(path.at(station),40.,[&](grid::CellCoord cell){world.addStatic(gen::cellColliders(plan,cell));});
        world.step();
        const auto ground=[&](P p,double s) {
            const double h=path.height(s);
            return world.groundBelow(p.x,p.y,h+1.5,h-3.);
        };
        // Hit actual collision triangles, including where the contact
        // changes owners from the road cut to the elevated span.
        double worst=0.;
        for (double lane:{-2.85,-1.7,0.,1.7,2.85}) {
            double previous=0.;
            for (double ds=-10.;ds<=10.;ds+=.125) {
                const double s=station+ds;
                const double h=ground(path.at(s,lane),s);
                REQUIRE(std::abs(h-path.height(s))<.17);
                if (ds>-10.) worst=std::max(worst,std::abs(h-previous));
                previous=h;
            }
        }
        CHECK(worst<.035);
        for (double direction:{-1.,1.}) {
            CAPTURE(direction);
            const auto lane=[&](double s) { return path.at(s,1.7*direction); };
            const auto origin=station-22.*direction;
            const auto a=lane(origin),d=lane(origin+direction)-a;
            phys::Vehicle car(world,gen::carSpec(gen::Model::Sedan),
                              {a.x,ground(a,origin)+.33,a.y},float(std::atan2(d.x,d.y)));
            double distance=-22.,error=0.;
            int loss=0,air=0;
            for (int i=0;i<720 && distance<18.;++i) {
                const auto p=car.position();
                const P here(p.x,p.z);
                const auto s=town::arcLength(path.road,here);
                distance=(s-station)*direction;
                const auto aim=lane(s+6.*direction)-here;
                const auto forward=car.body(1.f)[2];
                const double delta=std::remainder(std::atan2(aim.x,aim.y)-
                    std::atan2(double(forward.x),double(forward.z)),6.283185307179586);
                const auto steer=float(std::clamp(-1.6*delta,-1.,1.));
                car.drive({.throttle=car.forwardSpeed()<10.f ? .75f : 0.f,.steer=steer},phys::World::kStep);
                world.step();
                car.afterStep();
                if (std::abs(distance)<12.) {
                    error=std::max(error,glm::distance(lane(s),here));
                    air=car.wheelsOnGround()<2 ? air+1 : 0;
                    loss=std::max(loss,air);
                }
            }
            MESSAGE("Crossing ",station,", direction ",direction,", lane error ",error,
                    ", maximum step ",worst,", contact loss ",loss," frames");
            CHECK(distance>=18.);
            CHECK(error<1.);
            CHECK(loss<3);
            CHECK(car.wheelsOnGround()>=2);
        }
    }
}

TEST_CASE("mountain roads: both lanes stay continuous where a pass leaves an ungraded arterial") {
    using namespace pass_test;
    const auto& plan=plan42();
    const auto& net=plan.roads();
    const town::Road* pass=nullptr;
    const town::Road* parent=nullptr;
    bool back=false;
    double seam=1.e7;
    // Prefer a mouth where the incoming strips and the node are owned
    // by different cells. Keep this independent of generated road IDs.
    for (const auto& road:net.roads) {
        if (!town::mountainRoad(road)) continue;
        for (bool end:{false,true}) {
            const auto p=end ? road.pts.back() : road.pts.front();
            const auto cell=grid::cellAt(p.x,p.y);
            const auto local=p-grid::cellOrigin(cell);
            const double d=std::min({local.x,local.y,grid::kCellSize-local.x,grid::kCellSize-local.y});
            if (d>=seam) continue;
            for (const auto& ref:plan.roadsNear(cell,8.).roads) {
                const auto& r=*ref.road;
                if (r.kind!=town::RoadKind::Arterial || r.grade || r.pts.size()<3 || r.hood>=0 ||
                    ref.seedId>=net.roads.size() || ref.road!=&net.roads[ref.seedId]) continue;
                if (std::find(r.pts.begin()+1,r.pts.end()-1,p)==r.pts.end()-1) continue;
                parent=&r;
                pass=&road;
                back=end;
                seam=d;
            }
        }
    }
    REQUIRE(pass);
    REQUIRE(seam<12.);
    const Route turn(*pass),through(*parent);
    const auto node=back ? pass->pts.back() : pass->pts.front();
    const double station=town::arcLength(*parent,node);
    const double start=back ? turn.arc.back() : 0.;
    const V origin(node.x,turn.height(start),node.y);
    for (int lod:{0,1,2}) {
        CAPTURE(lod);
        std::vector<Face> pavement;
        cells(node,32.,[&](grid::CellCoord cell) {
            std::vector<Vertex> mesh;
            gen::addRoads(mesh,plan,cell,lod,false);
            const auto offset=grid::cellOrigin(cell);
            const auto local=origin-V(offset.x,0.,offset.y);
            for (std::size_t k=0;k+2<mesh.size();k+=3) {
                if (mesh[k].material!=unsigned(Material::Asphalt)) continue;
                const auto a=V(mesh[k].pos)-local;
                if (glm::length(a)<30.) pavement.push_back({a,V(mesh[k+1].pos)-local,V(mesh[k+2].pos)-local});
            }
        });
        double step=0.;
        for (bool approach:{false,true}) for (double side:{-2.,0.,2.}) {
            double previous=0.;
            const double from=approach ? 0. : -16.;
            for (double s=from;s<=16.;s+=.25) {
                const auto p=(approach ? turn.at(start+(back ? -s : s),side) : through.at(station+s,side))-node;
                double hit=1.e7;
                for (const auto& f:pavement) hit=std::min(hit,f.ray({p.x,4.,p.y},{0.,-1.,0.}));
                REQUIRE(hit<7.);
                if (s>from) step=std::max(step,std::abs(hit-previous));
                previous=hit;
            }
        }
        MESSAGE("Distance to seam ",seam,", maximum step ",step," m per 25 cm");
        CHECK(step<.06);
    }
}

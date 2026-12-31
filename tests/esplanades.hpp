#pragma once

#include "esplanade_view.hpp"
#include "esplanade_clearance.hpp"
#include "crowd/sidewalks.hpp"
#include "cars.hpp"
#include "gen/colliders.hpp"
#include "gen/paseo_hedges.hpp"
#include "gen/public_space.hpp"
#include "gen/road_mesh.hpp"
#include "mesh_checks.hpp"
#include "map_image.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"
#include <doctest.h>

namespace esplanade_test {
using namespace town::esplanade;

town::Road road(Point start,Point end) {
    return {town::RoadKind::Collector,width,3.,0,false,{start,end}};
}

TEST_CASE("esplanades: garden, mixed and double layouts leave room for every car to clear the trees") {
    std::array<int,3> rows{};
    std::array<int,5> styles{};
    for (int i=0;i<180;++i) {
        const Point start(242151.33+1000.*i,-1000423.07);
        const auto end=start+Point(.6,.8)*(50.2+i*.68);
        const auto r=road(start,end);
        REQUIRE(divided(r));
        const Block b(start,end);
        REQUIRE(b.active());
        rows[b.row(1).parking()+b.row(-1).parking()]++;
        for (const int side:{1,-1}) {
            const Row row=b.row(side);
            ++styles[int(row.style)];
            CHECK(paved(r,b.at(b.length*.5,lane*side)));
            CHECK(paved(r,b.at(.48*b.length,0.)));
            CHECK(paved(r,b.at(-1.6,4.*side)));
            CHECK(paved(r,b.at(b.length+1.6,4.*side)));
            CHECK_FALSE(paved(r,b.at(row.tree(0),2.*side)));
            if (!row.parking()) {
                CHECK(paved(r,b.at(row.seat(0,side),2.*side)));
                CHECK(paved(r,b.at(row.seat(0,side),3.48*side)));
            }
            for (int j=0;j<=row.groups();++j)
                CHECK_FALSE(paved(r,b.at(row.tree(j),5.85*side)));
            if (!row.parking()) continue;
            const auto beam=std::cos(row.angle()),depth=std::sin(row.angle());
            for (int g=0;g<row.groups();++g) {
                const auto stalls=row.stalls(g);
                CHECK(stalls.count>0);
                CHECK(stalls.pitch*(depth>0. ? depth : 1.)>2.91);
                for (int n=0;n<stalls.count;++n) {
                    const double centre=stalls.at(n);
                    for (double dx:{-1.08,1.08}) for (double dz:{-2.7,2.7}) {
                        const double t=centre+dz*beam-dx*depth;
                        const double d=stalls.depth+dz*depth+dx*beam;
                        CHECK(d<verge-.1);
                        CHECK(t>row.start(g)+.37);
                        CHECK(t<row.end(g)-.37);
                        CHECK(paved(r,b.at(t,d*side)));
                    }
                }
            }
        }
    }
    for (int n:styles) CHECK(n>10);
    for (int n:rows) CHECK(n>26);
}

TEST_CASE("esplanades: centre walk connects to the zebra and both carriageways stay outside the gardens") {
    const auto r=road({200.,200.},{320.,200.});
    town::RoadView view;
    view.roads.push_back({&r,0});
    const auto traffic=traffic::buildLanes(plan42(),&view);
    int lanes=0,walks=0;
    for (const auto& l:traffic.lanes) if (!l.link) {
        ++lanes;
        CHECK(std::abs(l.point(l.length()*.5).y-200.)==doctest::Approx(lane));
        CHECK(paved(r,l.point(l.length()*.5)));
        CHECK_FALSE(l.motorway);
    }
    CHECK(lanes==2);
    const auto paths=crowd::buildSidewalks(plan42(),&view);
    for (const auto& l:paths.lanes) if (!l.link && std::abs(l.point(2.).y-200.)<.001) {
        ++walks;
        CHECK(l.halfWidth==walk);
        CHECK(l.length()==doctest::Approx(120.-2.*(setback-1.6)));
        REQUIRE(!l.next.empty());
        for (int id:l.next) {
            const auto& link=paths.lanes.at(id);
            CHECK(link.crossing);
            CHECK(paved(r,link.point(.5*link.length())));
        }
    }
    CHECK(walks==2);
}

TEST_CASE("esplanades: right and left turns clear planted islands at crossings and ends") {
    for (bool crossing:{true,false}) {
        CAPTURE(crossing);
        town::Road along=road({20.,200.},{140.,200.});
        town::Road across{town::RoadKind::Street,9.,3.,0,false,{{140.,200.},{140.,315.}}};
        if (crossing) {
            along.pts.push_back({260.,200.});
            across.pts.insert(across.pts.begin(),{140.,85.});
        }
        town::RoadView view;
        view.roads={{&along,0},{&across,1}};
        const auto traffic=traffic::buildLanes(plan42(),&view);
        int turns=0;
        for (const auto& link:traffic.lanes) {
            if (!link.link || traffic.nodes[link.node].degree==1) continue;
            ++turns;
            const auto& next=traffic.lanes.at(link.next.front());
            CHECK(glm::dot(next.dir(0.),link.dir(link.length()))>.85);
            for (double s=0.;s<link.length();s+=.25) {
                const auto p=link.point(s),d=link.dir(s);
                CAPTURE(p.x);
                CAPTURE(p.y);
                for (double a:{-2.4,2.4}) for (double w:{-.96,.96}) {
                    const auto q=p+a*d+w*Point(-d.y,d.x);
                    CHECK(paved(along,q));
                }
            }
        }
        CHECK(turns==(crossing ? 12 : 2));
        const auto paths=crowd::buildSidewalks(plan42(),&view);
        int zebra=0;
        for (const auto& path:paths.lanes) {
            if (path.link || path.roadSide || std::abs(path.point(.1).y-200.)>.001) continue;
            CHECK(path.next.size()==2);
            for (int id:path.next) {
                const auto& link=paths.lanes.at(id);
                CHECK(link.crossing);
                CHECK(std::abs(link.pts.front().x-link.pts.back().x)<.02);
                ++zebra;
            }
        }
        CHECK(zebra==(crossing ? 8 : 4));
    }
}

TEST_CASE("esplanades: paseo planter hedges use matching yielding panels and retain the stone bases") {
    terrain::Island island(42);
    island.setGroundProfile([](std::uint64_t,Point) {return 12.;});
    town::Plot p;
    p.site=town::PublicSite::Paseo;
    p.seed=1;
    p.size={108.,36.};
    std::vector<gen::FencePanel> leaves;
    gen::paseo::panels(island,p,{},leaves);
    REQUIRE(leaves.size()==12);
    std::vector<Vertex> visible,collision;
    MeshBuilder draw(visible),hard(collision);
    gen::addPublicSpace(draw,island,p,{},0);
    gen::addPublicSpace(hard,island,p,{},0,true);
    int foliage=0;
    for (const auto& v:visible) if (v.material==std::uint32_t(Material::Hedge)) {
        ++foliage;
        CHECK(std::any_of(leaves.begin(),leaves.end(),[&](const auto& panel) {
            if (panel.style!=gen::FenceStyle::Hedge) return false;
            const auto d=glm::abs(v.pos-glm::mix(panel.a,panel.b,.5f));
            return d.x<=2.111f && d.z<=.5f*panel.width+.001f && d.y<=panel.height+.001f;
        }));
    }
    CHECK(foliage>0);
    for (const auto& v:collision) REQUIRE(v.material!=std::uint32_t(Material::Hedge));
    CHECK(collision.size()+foliage==visible.size());
    fire::Cell damage;
    damage.burntFences.push_back(leaves.front().midpoint());
    std::vector<Vertex> after;
    MeshBuilder scorched(after);
    gen::addPublicSpace(scorched,island,p,{},0,false,&damage);
    CHECK(after.size()+foliage/leaves.size()==visible.size());
}

void enterAndMove(const gen::CellColliders& group,const gen::Plant& car,bool parallel) {
    phys::World world;
    const auto fixed=world.addStatic(group);
    Cars fleet(world);
    fleet.addCell(group);
    const auto origin=grid::cellOrigin(group.cell);
    const glm::dvec3 centre=glm::dvec3(car.pos)+glm::dvec3(origin.x,0.,origin.y);
    const glm::dvec3 front(std::sin(car.yaw),0.,std::cos(car.yaw));
    const auto door=centre+glm::dvec3(front.z,0.,-front.x)*1.24;
    REQUIRE(fleet.enter(glm::vec3(door)));
    REQUIRE(fleet.drivenModel()==car.model);
    REQUIRE(fleet.drivenPaint()==car.tint);
    const double sign=parallel ? 1. : -1.;
    const auto before=fleet.driven()->precisePosition();
    for (int i=0;i<48;++i) {
        fleet.drive({.throttle=float(sign)},phys::World::kStep);
        world.step();
        fleet.afterStep();
    }
    const auto travelled=fleet.driven()->precisePosition()-before;
    CHECK(glm::dot(travelled,front)*sign>.20);
    CHECK(std::abs(travelled.y)<.8);
    CHECK(fleet.driven()->wheelsOnGround()>=2);
    world.remove(fixed);
}

double stripeHeight(const std::vector<Vertex>& mesh,glm::dvec3 centre);

// Only count items inside the block. The test samples the actual
// streamed collision groups, including the final tree and driveway filters.
void examine(const town::Plan& plan,const Block& b,std::set<Style>& driven) {
    std::set<std::pair<int,int>> cells;
    for (double t=-4.;t<b.length+12.;t+=5.) for (double d:{-b.margin(),0.,b.margin()}) {
        const auto p=b.at(t,d);
        const auto cell=grid::cellAt(p.x,p.y);
        cells.emplace(cell.x,cell.z);
    }
    int cars[2]{},trees[2]{},clipped[2]{},lamps=0,central=0;
    double garden=0.,walkway=0.,paint=0.,low=1.,high=-1.;
    for (const auto& [x,z]:cells) {
        const grid::CellCoord cell{x,z};
        const auto origin=grid::cellOrigin(cell);
        const auto along=[&](glm::vec3 p) {
            const auto v=origin+Point(p.x,p.z)-b.from;
            return Point(glm::dot(v,b.forward),glm::dot(v,b.right));
        };
        const auto inside=[&](Point p){return p.x>0. && p.x<b.length && std::abs(p.y)<b.margin()+.01;};
        const auto group=gen::cellColliders(plan,cell);
        for (const auto& car:group.cars) {
            const auto p=along(car.pos);
            if (!inside(p)) continue;
            const auto row=b.row(p.y>0. ? 1 : -1);
            CAPTURE(p.x);
            CAPTURE(p.y);
            CHECK(row.bay(p.x));
            CHECK(std::abs(std::abs(p.y)-row.stalls(row.groupAt(p.x)).depth)<.01);
            const auto angle=glm::dot(Point(std::sin(car.yaw),std::cos(car.yaw)),b.forward);
            CHECK(std::abs(std::abs(angle)-std::cos(row.angle()))<.001);
            ++cars[p.y>0.];
            // Exercise a complete supported bay per orientation. A car on
            // a cell seam would need the neighbouring static surface too.
            const auto away=glm::abs(Point(car.pos.x,car.pos.z)-grid::kCellSize*.5);
            if (std::max(away.x,away.y)<grid::kCellSize*.5-10. && driven.insert(row.style).second)
                enterAndMove(group,car,row.style==Style::Parallel);
        }
        for (const auto& tree:group.trees) {
            const auto p=along(tree.base);
            if (!inside(p)) continue;
            CHECK_FALSE(b.paved(b.at(p.x,p.y)));
            const auto d=std::abs(p.y);
            if (d<hedge) {
                ++central;
                CHECK(b.curb);
                CHECK(d>walk+.36);
                CHECK(d<hedge-.36);
            } else {
                if (b.curb) CHECK(d>curbEntry+1.);
                ++trees[p.y>0.];
            }
        }
        for (const auto& post:group.posts) {
            const auto p=along(post.base);
            if (!inside(p) || std::abs(post.height-4.76*.91)>.001) continue;
            CHECK(std::abs(std::abs(p.y)-b.row(1).lamp())<.005);
            CHECK_FALSE(b.paved(b.at(p.x,p.y)));
            ++lamps;
        }
        for (const auto& panel:group.hedges) {
            const auto p=along(.5f*(panel.a+panel.b));
            if (!inside(p)) continue;
            CHECK(panel.style==gen::FenceStyle::Hedge);
            CHECK_FALSE(b.paved(b.at(p.x,p.y)));
            CHECK(std::abs(p.y)-panel.width*.5>walk-.04);
            CHECK(std::abs(p.y)+panel.width*.5<hedge+.04);
            ++clipped[p.y>0.];
        }
        std::vector<Vertex> mesh;
        gen::addRoads(mesh,plan,cell,0);
        mesh_checks::forEachTriangle(mesh,[&](const Vertex& a,const Vertex& v,const Vertex& c) {
            const auto p=along((a.pos+v.pos+c.pos)/3.f);
            if (!inside(p)) return;
            const auto area=mesh_checks::triCross(a,v,c).y*.5;
            if (a.material==std::uint32_t(Material::Paving)) walkway+=area;
            if (a.material==std::uint32_t(Material::Ground)) garden+=area;
            if (a.material!=std::uint32_t(Material::TrimPaint)) return;
            paint+=area;
            const auto lift=stripeHeight(mesh,(a.pos+v.pos+c.pos)/3.f);
            low=std::min(low,lift);
            high=std::max(high,lift);
            const auto row=b.row(p.y>0. ? 1 : -1);
            if (!row.bay(p.x)) return;
            const auto stalls=row.stalls(row.groupAt(p.x));
            const Point normal((row.curb ? -1. : 1.)*std::sin(row.angle()),std::cos(row.angle()));
            for (const auto& point:{along(a.pos),along(v.pos),along(c.pos)}) {
                for (int i=0;i<stalls.count;++i) {
                    const auto delta=point-Point(stalls.at(i),p.y>0. ? stalls.depth : -stalls.depth);
                    if (row.style==Style::Parallel && std::abs(delta.x)>2.70) continue;
                    CHECK(std::abs(glm::dot(normal,delta))>1.20);
                }
            }
        });
    }
    CHECK(lamps==b.row(1).groups()+1);
    CHECK(central==(b.curb ? lamps : 0));
    CAPTURE(walkway);
    CAPTURE(garden);
    CAPTURE(paint);
    if (paint>0.) {
        CAPTURE(low);
        CAPTURE(high);
        CHECK(low>.015);
        CHECK(high<.045);
    }
    double pavedArea=b.length*2.*walk;
    for (int side:{-1,1}) if (!b.row(side).parking())
        pavedArea+=b.row(side).groups()*2.*benchHalf*(benchEdge-walk);
    CHECK(std::abs(walkway-pavedArea)<.05);
    CHECK(garden>(hedge-walk)*2.*b.length);
    for (int i=0;i<2;++i) {
        CAPTURE(i);
        CAPTURE(cars[i]);
        CAPTURE(trees[i]);
        CAPTURE(clipped[i]);
        const auto row=b.row(2*i-1);
        CHECK(trees[i]>=2);
        CHECK(clipped[i]>=row.groups());
        if (row.parking()) {
            CHECK(paint>1.);
            CHECK(cars[i]>0);
        } else CHECK(cars[i]==0);
    }
}

void checkRoutes(const town::Plan& plan,const Block& b);

TEST_CASE("esplanades: starting provinces contain walkable gardens and every orientation of parking" * doctest::test_suite("full")) {
    const town::Plan plan(town::province::startingArea(town::planet(42).front()));
    std::set<Style> driven;
    for (const std::string name:{"esplanade","esplanade-angled","esplanade-steep","esplanade-parallel",
                           "esplanade-square","esplanade-double","esplanade-curb"}) {
        CAPTURE(name);
        const auto scene=views::avenues::find(plan,name);
        REQUIRE(scene.has_value());
        const auto& b=scene->block;
        MESSAGE(name," at ",b.from.x,", ",b.from.y," length ",b.length," facing ",b.forward.x,",",b.forward.y);
        CHECK(b.active());
        if (name=="esplanade-curb") {
            std::set<Style> outside;
            CHECK(b.curb);
            examine(plan,b,outside);
            CHECK(!outside.empty());
        } else examine(plan,b,driven);
        checkRoutes(plan,b);
        if (name=="esplanade" || b.curb) {
            const auto centre=b.at(b.curb ? b.row(1).tree(1) : b.length*.5,0.);
            const double half=b.curb ? 20. : 64.;
            const auto map=town::mapImage(plan,128,half,centre);
            const auto green=[&](double d) {
                const auto px=town::mapPixel(b.right*d,128,half);
                const auto index=4*(int(px.x)+128*int(px.y));
                return map[index+1]>map[index]+30;
            };
            CHECK(green(b.row(1).treeLine()));
            CHECK(green(-b.row(-1).treeLine()));
            if (b.curb) CHECK(green(b.row(1).lamp()));
            CHECK_FALSE(green(0.));
            CHECK_FALSE(green(b.travel()));
        }
    }
    CHECK(driven.size()==4);
    int medians=0,inner=0,outer=0;
    for (int i=-1;i<=1;++i) for (int j=-1;j<=1;++j) {
        const auto tile=plan.roadLayout(town::layoutAt(plan.startCentre())+glm::ivec2(i,j));
        if (!tile) continue;
        for (const auto& r:tile->roads) if (divided(r)) {
            for (std::size_t k=1;k<r.pts.size();++k) {
                const Block b(r.pts[k-1],r.pts[k],curbside(r));
                if (!b.active()) continue;
                REQUIRE(openStrip(b,r,*tile));
                REQUIRE(openStrip(b,r,plan.roads()));
                ++medians;
                const int parking=int(b.row(1).parking())+int(b.row(-1).parking());
                if (b.curb) outer+=parking;
                else inner+=parking;
            }
        }
    }
    MESSAGE("checked ",medians," medians with ",inner," promenade and ",outer," sidewalk rows");
    CHECK(medians>12);
    CHECK(inner>0);
    CHECK(outer>0);
}
}

#include "avenue_routes.hpp"

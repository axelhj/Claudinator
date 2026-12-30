#pragma once

#include "crowd/mews.hpp"
#include "gen/mews_detail.hpp"
#include "gen/mews_glass.hpp"
#include "vertex_pack.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>
#include <cmath>
#include <set>

namespace mews_checks {

inline std::vector<gen::Placement> pair(float yaw,float taper,float gap,int side) {
    std::vector<gen::Placement> sites(2);
    const glm::vec2 along(std::cos(yaw),std::sin(yaw)),normal(-along.y,along.x);
    for (int i=0;i<2;++i) {
        auto& p=sites[i];
        p.type=gen::BuildingType::Loft;
        p.plot=-2-i;
        p.seed=i ? 87 : 44;
        p.forward=glm::normalize(normal*(i ? -1.f : 1.f)+along*taper);
        p.centre=glm::vec2(125.68f,131.37f)+p.forward*(7.f+gap*.5f);
        p.mewsSide=std::int8_t(side);
        p.mewsStep=i ? -1 : 1;
        p.footprint={{-8,-7},{8,7}};
        p.lot={{-10,-7.5f},{10,9.f}};
        p.base=i ? 24.7f : 24.f;
        p.footing=p.base-.3f;
        p.walk.width=1.48f;
        p.walk.mouth=1.48f;
        p.walk.front=p.forward;
        p.walk.start={0,7.f};
        p.walk.gate={0,9.5f};
        p.walk.verge=1.44f;
    }
    return sites;
}

inline float distance(glm::vec2 pos,const std::vector<gen::Placement>& sites) {
    float gap=1.e6f;
    for (const auto& p:sites) {
        const auto local=gen::mews::local(p,pos);
        gap=std::min(gap,gen::parcel::distance(p.footprint,p.outline,local));
    }
    return gap;
}

} // namespace mews_checks

TEST_CASE("mews: a facing wall projects only on rear lobby glass at either detail level") {
    for (float yaw:{0.f,.67f,2.1f}) for (float taper:{0.f,.025f,-.04f}) {
        auto sites=mews_checks::pair(yaw,taper,4.85f,1);
        auto& p=sites[0];
        auto& other=sites[1];
        p.type=gen::BuildingType::HighRise;
        for (int lod:{0,1}) {
            const unsigned material=unsigned(lod ? Material::Glass : Material::CarGlass);
            const unsigned tag=lod ? 0x57000000u : 0x57123456u;
            const auto glass=[&](float x,float z,float n) {
                return Vertex{{x,1.3f,z},{0.f,0.f,n},{.1f,.26f},{1,1,1},material,tag};
            };
            std::array v{glass(-6,-7,-1),glass(6,-7,-1),glass(1,7,1),glass(-1,-7,-1),glass(-2,-7,-1)};
            v[3].windowId=0x58000000u;
            v[4].material=unsigned(Material::Lamp);
            const auto before=v;
            gen::mews::lobbyReflection(v,p,other);
            for (std::size_t i=0;i<v.size();++i) {
                CHECK(v[i].uv==before[i].uv);
                CHECK(v[i].pos==before[i].pos);
                CHECK(v[i].windowId==before[i].windowId);
                CHECK(v[i].material==before[i].material);
                if (i>=2) {
                    CHECK(v[i].color==before[i].color);
                    continue;
                }
                const auto c=pack::unpack(pack::vertex(v[i])).color;
                const float along=c.g<1 ? -c.r : c.r;
                const float extent=c.g<1 ? c.g*128.f : c.g;
                CHECK(std::abs(extent-8.f)<.09f);
                CHECK(std::abs(along-v[i].pos.x)<.38f);
                const auto hit=p.centre+gen::mews::right(p)*v[i].pos.x-p.forward*(c.b+7.f);
                CHECK(std::abs(gen::mews::local(other,hit).y+7.f)<.085f);
            }
        }
    }
}

TEST_CASE("mews: oblique rear walls connect two streets without crossing structures or cut-through gates") {
    using namespace gen;
    float nearest=1.e6f;
    constexpr glm::dvec2 origin(4631172.4,-2214428.2);
    for (int side:{-1,1}) for (float yaw:{0.f,1.f,1.42f,2.4f,3.8f}) for (float taper:{-.068f,0.f,.068f}) {
        auto sites=mews_checks::pair(yaw,taper,4.85f,side);
        const auto& a=sites[0];
        const auto& b=sites[1];
        const auto route=mews::path(a,b,side);
        REQUIRE(mews::suitable(route,a,b));
        CHECK(mews::clear(route,sites));
        CHECK(route.last-route.first>14.f);
        const auto lot=[&](const Placement& p) {
            town::Plot q;
            q.centre=origin+glm::dvec2(p.centre);
            q.size=glm::dvec2(p.footprint.size())+.25;
            q.front=glm::normalize(glm::dvec2(p.forward));
            return q;
        };
        auto left=lot(a),right=lot(b);
        CHECK(crowd::mews::facing(left,right));
        CHECK(crowd::mews::facing(right,left));
        right.centre+=right.front*8.;
        CHECK_FALSE(crowd::mews::facing(left,right));
        right.centre=lot(b).centre+right.right()*19.;
        CHECK_FALSE(crowd::mews::facing(left,right));
        for (auto v:route.line) CHECK(route.covers(v,.02f));
        CHECK_FALSE(route.covers(a.centre,.45f));
        for (bool reverse:{false,true}) {
            const auto lane=crowd::mews::path(route,origin,reverse);
            CHECK(lane.pts.front()==origin+glm::dvec2(route.line[reverse ? 3 : 0]));
            CHECK(lane.pts.back()==origin+glm::dvec2(route.line[reverse ? 0 : 3]));
            for (double s=0;s<lane.length();s+=.17)
                nearest=std::min(nearest,mews_checks::distance(glm::vec2(lane.point(s)-origin),sites));
        }
        auto blocked=sites;
        auto& kiosk=blocked.emplace_back();
        kiosk.centre=route.at(.5f*(route.first+route.last));
        kiosk.footprint={{-.37f,-.21f},{.3f,.21f}};
        CHECK_FALSE(mews::clear(route,blocked));
        blocked.pop_back();
        CHECK(mews::paths(blocked).size()==1);
        std::swap(blocked[0],blocked[1]);
        CHECK(mews::paths(blocked).empty());
        auto other=b;
        other.base=a.base+2.6f;
        CHECK_FALSE(mews::suitable(route,a,other));
        other=b;
        other.centre-=other.forward*2.7f;
        CHECK_FALSE(mews::suitable(mews::path(a,other,side),a,other));
        other=b;
        other.centre+=other.forward*6.f;
        CHECK_FALSE(mews::suitable(mews::path(a,other,side),a,other));
    }
    CHECK(nearest>1.17f);
}

TEST_CASE("mews: pavement is continuous on a slope and overhead fixtures follow both occupied walls") {
    using namespace gen;
    std::vector<Vertex> ground;
    TerrainSurface surface(ground,32,256.);
    const auto height=[](float x,float z){return 24.f+.042f*(x-128)-.027f*(z-128);};
    for (int z=0;z<256;z+=8) for (int x=0;x<256;x+=8) {
        surface.quadOffsets.push_back(ground.size());
        for (auto local:{glm::vec2(0,0),{0,8},{8,0},{8,0},{0,8},{8,8}}) {
            const float a=x+local.x,b=z+local.y;
            ground.push_back({{a,height(a,b),b},glm::normalize(glm::vec3(-.042f,1,.027f)),{},{},0,0});
        }
    }
    surface.quadOffsets.push_back(ground.size());
    std::size_t peak[2]{},top[2]{};
    for (int side:{-1,1}) for (float yaw:{.07f,.315f,1.55f,2.3f,4.9f}) for (float taper:{-.062f,0.f,.062f}) {
        auto sites=mews_checks::pair(yaw,taper,4.81f,side);
        while (!parcel::alley::shaded(sites[0],true)) ++sites[0].seed;
        const auto route=mews::path(sites[0],sites[1],side);
        float length=0.f;
        for (int k=0;k<3;++k) length+=glm::distance(route.line[k],route.line[k+1]);
        const float a=std::max(1.38f,route.first+.23f);
        const float b=std::min(glm::distance(route.line[1],route.line[2])-1.38f,route.last-.23f);
        const float expected=length*2.f*mews::kHalfWidth+
            (b-a)*(route.halfWidth(a)+route.halfWidth(b)-2.f*mews::kHalfWidth);
        for (int lod=0;lod<3;++lod) {
            CAPTURE(lod);
            std::vector<Vertex> out;
            MeshBuilder m(out);
            m.windowId=137;
            mews::paving(out,surface,route,42,lod);
            if (lod==2) {
                mews::draw(m,sites,&surface,nullptr,true,lod);
                CHECK(out.empty());
                continue;
            }
            mesh_checks::checkValid(out,.995f);
            peak[lod]=std::max(peak[lod],out.size()/3);
            int iron=0;
            float metalEdge=1.e6f;
            for (const auto& v:out) if (v.material==unsigned(Material::Aluminum)) {
                ++iron;
                const auto p=glm::vec2(v.pos.x,v.pos.z)-route.line[1];
                metalEdge=std::min(metalEdge,std::abs(glm::dot(p,route.across)));
            }
            if (lod) CHECK((iron>=6 && iron<48));
            else CHECK(iron>=48);
            CHECK(metalEdge==doctest::Approx(mews::kHalfWidth).epsilon(.0001));
            float area=0.f,worst=0.f;
            mesh_checks::forEachTriangle(out,[&](const auto& a,const auto& b,const auto& c) {
                area+=mesh_checks::triCross(a,b,c).y*.5f;
                const auto p=a.pos;
                worst=std::max(worst,std::abs(p.y-height(p.x,p.z)-(lod ? .052f : .016f)));
            });
            CHECK(std::abs(area-expected)<.005f);
            CHECK(worst<.00002f);
            out.clear();
            mews::draw(m,sites,nullptr,nullptr,true,lod);
            mesh_checks::checkValid(out,.99f);
            CHECK(m.windowId==137);
            top[lod]=std::max(top[lod],out.size()/3);
            bool cloth=false,lamp=false,low=false;
            for (const auto& v:out) {
                cloth|=v.material==unsigned(Material::Cloth);
                lamp|=v.windowId==kEntryLight;
                low|=v.pos.y<27.2f;
            }
            CHECK(cloth);
            CHECK(lamp==!lod);
            CHECK_FALSE(low);
            for (const auto& p:sites) {
                out.clear();
                fire::Cell damage;
                auto& hole=damage.buildings.emplace_back();
                hole.seed=p.seed;
                hole.breaches.emplace_back();
                mews::draw(m,sites,nullptr,&damage,true,lod);
                CHECK(out.empty());
            }
        }
    }
    MESSAGE("mews triangles paving ",peak[0],", ",peak[1],", fittings ",top[0],", ",top[1]);
    CHECK(peak[0]<230);
    CHECK(peak[1]<136);
    CHECK(top[0]<300);
    CHECK(top[1]<=36);
}

TEST_CASE("mews: through walks leave one genuine pavement and emerge on the next" * doctest::test_suite("full")) {
    using namespace town;
    const auto& plan=planOf(planet(42).front());
    int routes=0;
    float nearest=1.e6f;
    std::set<std::uint64_t> origins;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(layoutAt(city.centre));
        REQUIRE(tile);
        const auto centre=layoutCentre(tile->cell);
        const auto roads=plan.roadsNear(centre-.5*kLayoutSize,centre+.5*kLayoutSize);
        const auto walks=crowd::buildSidewalks(plan,&roads);
        for (std::size_t k=0;k<walks.lanes.size();++k) {
            const auto& lane=walks.lanes[k];
            if (lane.link || lane.roadSide || lane.halfWidth!=crowd::mews::kHalfWidth) continue;
            const auto mid=lane.point(lane.length()*.5);
            if (layoutAt(mid)!=tile->cell) continue;
            ++routes;
            const auto cell=grid::cellAt(mid.x,mid.y);
            const auto origin=grid::cellOrigin(cell);
            const auto sites=gen::planCell(plan,cell);
            const gen::Driveways access(plan,cell,sites);
            origins.insert(grid::key(cell));
            REQUIRE(lane.next.size()==1);
            const auto& exit=walks.lanes.at(lane.next.front());
            REQUIRE(exit.link);
            REQUIRE(exit.next.size()==1);
            const auto& onward=walks.lanes.at(exit.next.front());
            REQUIRE_FALSE(onward.link);
            CHECK(onward.roadSide!=0.f);
            const auto in=std::find_if(walks.lanes.begin(),walks.lanes.end(),[&](const auto& link) {
                return link.link && link.next.size()==1 && link.next[0]==int(k);
            });
            REQUIRE(in!=walks.lanes.end());
            CHECK(in->pts.back()==lane.pts.front());
            CHECK(exit.pts.front()==lane.pts.back());
            CHECK(in->length()<4.25);
            CHECK(exit.length()<4.25);
            CHECK(glm::distance(in->pts.front(),exit.pts.back())>16.);
            int openings=0;
            gen::mews::each(sites,[&](const auto& a,const auto& b,const gen::mews::Path& path) {
                const auto p=origin+glm::dvec2(path.line[0]),q=origin+glm::dvec2(path.line[3]);
                if (p!=lane.pts.front() && p!=lane.pts.back()) return;
                CHECK((q==lane.pts.front() || q==lane.pts.back()));
                ++openings;
                CHECK(a.plot!=b.plot);
                CHECK(crowd::mews::facing(tile->plots[-2-a.plot],tile->plots[-2-b.plot]));
                CHECK(glm::dot(a.forward,b.forward)<-.98f);
                CHECK(gen::mews::suitable(path,a,b));
                CHECK(gen::mews::clear(path,sites));
                CHECK(gen::mews::access(path,*tile,cell));
                for (auto v:path.line) CHECK(access.blocked(v,.25f));
            });
            CHECK(openings==1);
            for (const auto* l:{&*in,&lane,&exit}) for (double s=0;s<l->length();s+=.24) {
                const auto p=glm::vec2(l->point(s)-origin);
                nearest=std::min(nearest,mews_checks::distance(p,sites));
            }
        }
        if (origins.size()>=9) break;
    }
    MESSAGE("mews ",routes," routes in ",origins.size()," cells, nearest wall ",nearest," m");
    CHECK(routes>=15);
    CHECK(origins.size()>=8);
    CHECK(nearest>1.05f);
}

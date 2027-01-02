#pragma once
#include "hud.hpp"
#include "battle_site.hpp"
#include "map_tiles.hpp"
#include "map_shortcut.hpp"
#include "map_fuel.hpp"
#include "map_legend.hpp"
#include "esplanade.hpp"
#include "rural_surface.hpp"
#include "missions/director.hpp"

#include <imgui.h>
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <future>
#include <optional>
#include <utility>
#include <vector>
class MapSurface {
public:
    explicit MapSurface(const town::Plan& plan):plan_(plan),index_(plan) {}

    bool islands(glm::dvec2& p,double& mpp,glm::dvec2 size) { return shortcuts_.islands(index_,p,mpp,size); }
    void releaseImages() { tiles_.releaseImages(); }
    bool idle() const {
        return index_.idle() && tiles_.idle() && fuel_.idle() &&
            (!roadsPending_.valid() || roadsPending_.wait_for(std::chrono::seconds(0))==std::future_status::ready);
    }
    bool captureReady(glm::dvec2 centre,double mpp) const {
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        const glm::dvec2 half = glm::dvec2(size.x, size.y) * (.5 * mpp);
        return index_.ready() && tiles_.ready() && (std::max(half.x, half.y) > kMapStreetHalf ||
               (fuel_.ready() && glm::all(glm::greaterThanEqual(centre - half, localRoads_.lo)) &&
                glm::all(glm::lessThanEqual(centre + half, localRoads_.hi))));
    }

    // The world map owns the camera across neighbouring charts.
    std::optional<glm::dvec2> draw(glm::dvec2& centre,double& mpp,std::optional<glm::dvec2> pin,
              glm::dvec2 player,glm::vec2 facing,const std::vector<missions::Blip>& blips,
              const std::vector<battle::MapUnit>& units,const std::vector<battle::Site>& sites,town::MapPatrol police,
              const auto& preview) {
        ImGuiIO& io = ImGui::GetIO();
        const ImVec2 size = io.DisplaySize;
        const glm::dvec2 mid(size.x * 0.5, size.y * 0.5);
        const auto screen = [&](glm::dvec2 w) { const glm::dvec2 s = mid + (w - centre) / mpp; return ImVec2(float(s.x), float(s.y)); };
        const auto world = [&](ImVec2 s) { return centre + (glm::dvec2(s.x, s.y) - mid) * mpp; };

        const bool overMap = ImGui::IsMousePosValid() && io.MousePos.x >= 0.0f && io.MousePos.x < size.x &&
                             io.MousePos.y >= 0.0f && io.MousePos.y < size.y;
        const auto& harbours = plan_.harbours();
        const auto& airfields = plan_.airfields();
        const float height=std::max(1.f,size.y);
        shortcuts_.apply(plan_,index_,player,centre,mpp,height);
        auto& index=index_.poll();
        auto& places=index.places;
        const auto visible = [&](ImVec2 p) {
            return p.x >= 0 && p.y >= 0 && p.x <= size.x && p.y <= size.y;
        };
        const float shopRadius = mpp > 16. ? 5.f : 9.f;
        const auto* hover = overMap ? town::closestShowroom(plan_, world(io.MousePos), (shopRadius + 2.f) * mpp) : nullptr;
        const auto* passHere=overMap ? places.passes.under(world(io.MousePos),mpp) : nullptr;
        if (overMap && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            const auto at=world(io.MousePos);
            const auto hit=[&](glm::dvec2 gate,float radius) {
                return visible(screen(gate)) && town::mapTriangle((at-gate)/mpp,radius);
            };
            for (const auto i:places.largeAirports)
                if (hit(airfields[i].gate(),mapkey::kJetRadius)) return airfields[i].gate();
            auto destination = town::mapDestination(at, plan_.bounds());
            if (const auto* q=places.quarries.under(at,mpp)) destination=town::MapQuarries::entry(*q);
            if (passHere) destination=passHere->at;
            if (hover && hit(hover->gate(),shopRadius)) destination=hover->gate();
            const auto click=world(io.MousePos)+glm::dvec2(0.,mapkey::frontLift(mpp)*mpp);
            double nearest=23.*mpp;
            for (const auto& site:sites) {
                const double distance=glm::distance(click,site.centre);
                if (distance<=nearest) { nearest=distance; destination=site.approach; }
            }
            return destination;
        }
        const glm::dvec2 viewHalf = mid * mpp;
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        dl->AddRectFilled({0, 0}, size, IM_COL32(12, 34, 78, 255));
        const bool underlay=!tiles_.ready() && preview(dl,centre,mpp);
        tiles_.draw(plan_,dl,screen,centre,viewHalf,mpp,underlay);
        if (std::max(viewHalf.x, viewHalf.y) <= kMapStreetHalf) {
            updateRoads(centre, viewHalf);
            if (mpp<7.) places.quarries.haulRoads(centre,glm::length(viewHalf),[&](auto a,auto b) {
                dl->AddLine(screen(a),screen(b),mapkey::kGravel,std::clamp(float(7./mpp),1.6f,5.f));
            });
            const glm::dvec2 lo = centre - viewHalf, hi = centre + viewHalf;
            for (int pass = 0; pass < 2; ++pass)
                for (const LocalRoad& road : localRoads_.segments)
                    if (road.major == bool(pass) && intersects(road.a, road.b, lo, hi))
                        road.draw(mpp,[&](auto a,auto b,float width,ImU32 colour){
                            dl->AddLine(screen(a),screen(b),colour,width);
                        });
        }

        if (places.passes.selected && mpp<14.) {
            const auto& pass=places.passes.all[*places.passes.selected];
            const auto& path=plan_.roads().roads[pass.road].pts;
            for (std::size_t j=1;j<path.size();++j)
                if (intersects(path[j-1],path[j],centre-viewHalf,centre+viewHalf))
                    dl->AddLine(screen(path[j-1]),screen(path[j]),mapkey::kPass,4.f);
        }
        const float wide = mpp > 250.0 ? 1.7f : 2.5f;
        for (int pass = 0; pass < 2; ++pass)
            index.visit(centre-viewHalf-50.*mpp,centre+viewHalf+50.*mpp,[&](const town::MapLine& l) {
                const ImVec2 a = screen(l.a), b = screen(l.b);
                if (std::max(a.x, b.x) < -50.0f || std::min(a.x, b.x) > size.x + 50.0f || std::max(a.y, b.y) < -50.0f || std::min(a.y, b.y) > size.y + 50.0f) return;
                const float w = std::max(wide, float(l.width / mpp)) + (pass == 0 ? wide * 0.8f : 0.0f);
                const ImU32 c = pass == 0 ? IM_COL32(40, 20, 0, 150) : l.deck ? mapkey::kBridge : l.urban ? mapkey::kUrbanHighway : mapkey::kHighway;
                dl->AddLine(a, b, c, w);
                if (w > 3.0f) dl->AddCircleFilled(b, w * 0.5f, c);
            });
        for (const auto& field : airfields) {
            const auto strip=[&](glm::dvec2 p,glm::dvec2 q,double metres) {
                const float width=std::max(2.f,float(metres/mpp));
                dl->AddLine(screen(p),screen(q),IM_COL32(23,27,35,255),width+2.f);
                dl->AddLine(screen(p),screen(q),IM_COL32(183,190,197,255),width);
            };
            if (field.widebodyAirport()) strip(field.at(town::hub::crossU,-town::hub::halfLength),
                field.at(town::hub::crossU,town::hub::halfLength),2.*town::hub::halfWidth);
            strip(field.at(-field.length*.5,0.),field.at(field.length*.5,0.),field.width);
        }
        if (mpp >= 28.0)
            for (const auto& place : plan_.towns()) {
                if (!place.village) continue;
                const auto p = screen(place.centre);
                if (p.x < 0 || p.y < 0 || p.x > size.x || p.y > size.y) continue;
                dl->AddCircleFilled(p, 3.2f, IM_COL32(32, 38, 37, 235));
                dl->AddCircleFilled(p, 2.0f, mapkey::kVillage);
            }
        for (const auto& marker : tiles_.villages()) {
            const auto p = screen(marker.at);
            const auto ink=IM_COL32(32,38,37,235);
            const float radius=marker.helicopter ? 5.5f : marker.radius;
            dl->AddCircleFilled(p,radius+1.3f,ink);
            dl->AddCircleFilled(p,radius,mapkey::kVillage);
            if (marker.helicopter) {
                for (float dx:{-2.f,2.f}) dl->AddLine({p.x+dx,p.y-3.f},{p.x+dx,p.y+3.f},ink,1.5f);
                dl->AddLine({p.x-2.f,p.y},{p.x+2.f,p.y},ink,1.5f);
            }
        }
        if (!underlay && !tiles_.overviewReady() && !tiles_.ready())
            dl->AddText({float(mid.x) - 40.0f, float(mid.y)}, IM_COL32(255, 255, 255, 230), "drawing the map...");
        for (const missions::Blip& b : blips) {
            if (b.airbase || (!b.objective && glm::distance(b.at, player) > kLandmarkRange)) continue;
            const ImVec2 p = screen(b.at);
            if (b.objective) {
                dl->AddCircle(p, 11.0f, IM_COL32(0, 0, 0, 220), 0, 6.0f);
                dl->AddCircle(p, 11.0f, hud::colourOf(b.colour), 0, 3.5f);
            } else {
                dl->AddCircleFilled(p, 8.0f, IM_COL32(0, 0, 0, 220));
                dl->AddCircleFilled(p, 6.0f, hud::colourOf(b.colour));
            }
        }
        if (mpp<=520.) for (const auto& pass:places.passes.all)
            if (const auto p=screen(pass.at);visible(p)) mapkey::mountain(dl,p);
        for (auto at:fuel_.visible(plan_,centre,viewHalf))
            if (visible(screen(at))) mapkey::fuel(dl,screen(at));
        for (const auto& harbour : harbours) {
            const auto p = screen(harbour.gate());
            if (!visible(p)) continue;
            mapkey::landmark(dl, p, mapkey::kHarbour);
        }
        for (const auto i : places.airports) {
            const auto p = screen(airfields[i].gate());
            if (visible(p) && !town::largeAirport(airfields[i])) mapkey::triangle(dl, p, mapkey::kAirport);
        }
        if (mpp<=140.) {
            places.quarries.visible(centre,glm::length(viewHalf),[&](auto at) {
                if (const auto p=screen(at);visible(p)) mapkey::quarry(dl,p);
            });
            for (auto at:places.railStops) if (const auto p=screen(at);visible(p)) mapkey::station(dl,p);
            for (auto at:places.oases) if (const auto p=screen(at);visible(p)) mapkey::oasis(dl,p);
        }
        const town::MapPlaces::City* cityUnder=nullptr;
        for (const auto& city : places.cities) {
            const auto p = screen(city.centre);
            if (!visible(p)) continue;
            const float radius = city.radius >= 12000.0 ? 5.0f : 3.5f;
            dl->AddCircleFilled(p, radius + 1.5f, IM_COL32(23, 27, 35, 245));
            dl->AddCircleFilled(p, radius, mapkey::kCity);
            if (overMap && std::hypot(p.x-io.MousePos.x,p.y-io.MousePos.y)<radius+2.f) cityUnder=&city;
        }
        for (const auto& shop:plan_.showrooms()) {
            const auto p=screen(shop.gate());
            if (visible(p)) mapkey::triangle(dl, p, mapkey::kShowroom, shopRadius);
        }
        for (const auto& s:sites) if (visible(screen(s.centre))) mapkey::front(dl,screen(s.centre),mpp);
        for (const auto& unit:units) {
            const auto p=screen(unit.at);
            if (visible(p)) mapkey::unit(dl,p,unit.kind,unit.side,mpp);
        }
        for (auto at:fuel_.gunshops())
            if (visible(screen(at))) mapkey::gunshop(dl,screen(at),mpp>16. ? 3.2f : 5.5f);
        for (const auto i : places.bases) {
            const auto p = screen(airfields[i].gate());
            if (!visible(p)) continue;
            hud::militaryMarker(dl, p, 8.5f);
        }
        for (auto it = places.largeAirports.rbegin(); it != places.largeAirports.rend(); ++it) {
            const auto p = screen(airfields[*it].gate());
            if (visible(p)) mapkey::triangle(dl, p, mapkey::airportColour(airfields[*it]), mapkey::kJetRadius);
        }
        for (auto at:places.barracks) if (const auto p=screen(at);visible(p)) mapkey::barracks(dl,p);
        for (auto at:places.abandonedFields.dots)
            if (const auto p=screen(at);visible(p)) mapkey::abandonedField(dl,p);
        for (auto at:police.units)
            if (const auto p=screen(at-police.origin);visible(p)) mapkey::police(dl,p);
        if (pin && visible(screen(*pin))) hud::drawPin(dl, screen(*pin), 1.0f, mapkey::kPin);
        const float f = glm::length(facing);
        if (visible(screen(player))) hud::arrow(dl, screen(player), f > 1e-4f ? facing / f : glm::vec2(0.0f, -1.0f), 13.0f, IM_COL32(255, 255, 255, 255));

        mapkey::draw(dl, size, mpp, places, !harbours.empty(),!sites.empty(),!police.units.empty());
        const auto* label=passHere;
        if (!label && places.passes.selected && mpp<14.) label=&places.passes.all[*places.passes.selected];
        if (hover) mapkey::showroomLabel(dl, screen(hover->gate()), shopRadius, hover->kind);
        else if (cityUnder) mapkey::cityLabel(dl,*cityUnder);
        else if (label && visible(screen(label->at))) mapkey::passLabel(dl,screen(label->at),screen(player),*label);
        return {};
    }

    void mini(ImDrawList* dl, ImVec2 c, float r, glm::dvec2 player, float yaw, double range,
              const std::vector<battle::MapUnit>& units,town::MapPatrol police,std::optional<glm::dvec2> pin) {
        glm::dvec2 origin;
        double half;
        const MapTileImage* image = tiles_.minimap(plan_, player, range, origin, half);
        if (range <= kStreetRange) updateRoads(player, glm::dvec2(range));
        const glm::dvec2 fwd(std::sin(yaw), -std::cos(yaw)), right(std::cos(yaw), std::sin(yaw));
        const auto world = [&](glm::dvec2 s) { return player + (right * s.x - fwd * s.y) * (range / r); };                        
        const auto screen = [&](glm::dvec2 w) {
            const glm::dvec2 d = (w - player) * (r / range);
            return ImVec2(c.x + float(glm::dot(d, right)), c.y - float(glm::dot(d, fwd)));
        };
        if (image) {
            constexpr int kN = 48;
            const auto uv = [&](glm::dvec2 s) {
                const auto t = (world(s) - origin + half) / (half * 2.0);
                return ImVec2(float(t.x), float(t.y));
            };
            const ImU32 col = IM_COL32(157, 177, 191, 118);
            dl->PushTextureID(image->id());
            const unsigned base = dl->_VtxCurrentIdx;
            dl->PrimReserve(kN * 3, kN + 1);
            dl->PrimWriteVtx(c, uv({0.0, 0.0}), col);
            for (int i = 0; i < kN; ++i) {
                const double a = 6.283185307179586 * i / kN;
                const glm::dvec2 s(std::cos(a) * r, std::sin(a) * r);
                dl->PrimWriteVtx({c.x + float(s.x), c.y + float(s.y)}, uv(s), col);
            }
            for (int i = 0; i < kN; ++i) {
                dl->PrimWriteIdx(ImDrawIdx(base));
                dl->PrimWriteIdx(ImDrawIdx(base + 1 + unsigned(i)));
                dl->PrimWriteIdx(ImDrawIdx(base + 1 + unsigned((i + 1) % kN)));
            }
            dl->PopTextureID();
        }
        const auto line = [&](glm::dvec2 a, glm::dvec2 b, float width, ImU32 colour) {
            const glm::dvec2 d = b - a, f = a - player;
            const double a2 = glm::dot(d, d);
            if (a2 < 1e-6) return;
            const double dot = glm::dot(f, d), radius = range * (1.0 - 2.0 / r);
            const double disc = dot * dot - a2 * (glm::dot(f, f) - radius * radius);
            if (disc <= 0.0) return;
            const double root = std::sqrt(disc);
            const double t0 = std::max(0.0, (-dot - root) / a2), t1 = std::min(1.0, (-dot + root) / a2);
            if (t0 >= t1) return;
            dl->AddLine(screen(a + d * t0), screen(a + d * t1), colour, width);
        };
        if (range <= kStreetRange)
            for (int pass = 0; pass < 2; ++pass)
                for (const LocalRoad& road : localRoads_.segments)
                    if (road.major == bool(pass))
                        road.draw(range/r,line);
        auto& index=index_.poll();
        if (range<=kStreetRange)
            index.places.quarries.haulRoads(player,range,[&](auto a,auto b){line(a,b,1.8f,mapkey::kGravel);});
        index.visit(player-range,player+range,[&](const auto& l){
            line(l.a,l.b,std::clamp(float(l.width*r/range),2.1f,4.f),
                 l.deck ? mapkey::kBridge : l.urban ? mapkey::kUrbanHighway : mapkey::kHighway);
        });

        for (auto at:index.places.barracks)
            if (glm::distance(at,player)<=range*(1.-4./r)) mapkey::barracks(dl,screen(at),1.85f);
        for (auto at:index.places.abandonedFields.dots)
            if (glm::distance(at,player)<=range*(1.-4./r)) mapkey::abandonedField(dl,screen(at),1.85f);
        hud::arrow(dl, c, {0.0f, -1.0f}, 12.0f, IM_COL32(15, 20, 26, 255));
        hud::arrow(dl, c, {0.0f, -1.0f}, 9.0f, IM_COL32(255, 255, 255, 255));
        for (auto at:fuel_.visible(plan_,player,glm::dvec2(range)))
            if (glm::distance(at,player)<=range*(1.-2./r)) mapkey::fuel(dl,screen(at));
        const auto mark = [&](glm::dvec2 at, ImU32 colour) {
            if (glm::distance(at, player) <= range * (1.0 - 7.0 / r))
                mapkey::landmark(dl, screen(at), colour);
        };
        for (const auto& harbour : plan_.harbours()) mark(harbour.gate(), mapkey::kHarbour);
        const double edge = range * (1.0 - 8.0 / r);
        index.places.quarries.visible(player,edge,[&](auto at) {
            if (glm::distance(player,at)*r/range>14.) mapkey::quarry(dl,screen(at),2.f);
        });
        for (auto at:index.places.railStops) if (glm::distance(at,player)<edge) mapkey::station(dl,screen(at),4.f);
        for (auto at:index.places.oases) if (glm::distance(at,player)<edge) mapkey::oasis(dl,screen(at),4.f);
        for (const auto& shop:plan_.showrooms())
            if (glm::distance(shop.gate(),player)<edge) mapkey::triangle(dl, screen(shop.gate()), mapkey::kShowroom, 6.5f);
        for (auto at:fuel_.gunshops()) if (glm::distance(at,player)<edge) mapkey::gunshop(dl,screen(at));
        mapkey::nearbyAirports(dl, plan_, screen, player, edge, kLandmarkRange);
        for (const auto& unit:units) if (unit.inRange(player,range))
            mapkey::unit(dl,screen(unit.at),unit.kind,unit.side,range/r);
        for (auto at:police.units)
            mapkey::police(dl,screen(town::MapPatrol::bearing(player,at,edge)),4.4f);
        if (pin) {
            const auto delta = *pin - player;
            const double distance = glm::length(delta);
            if (distance <= edge) {
                hud::drawPin(dl, screen(*pin), 0.8f, mapkey::kPin);
            } else {
                const auto bearing = delta / distance;
                const glm::vec2 direction(glm::dot(bearing, right), -glm::dot(bearing, fwd));
                const ImVec2 rim(c.x + direction.x * (r - 10.0f), c.y + direction.y * (r - 10.0f));
                hud::arrow(dl, rim, direction, 7.0f, mapkey::kPin);
            }
        }
    }

private:
    MapTiles tiles_;
    town::MapFuel fuel_;
    const town::Plan& plan_;
    static constexpr double kLandmarkRange = 100000.0;
    static constexpr double kStreetRange = 880.0;
    static constexpr double kMapStreetHalf = 3000.0;
    static bool intersects(glm::dvec2 a, glm::dvec2 b, glm::dvec2 lo, glm::dvec2 hi) {
        return glm::all(glm::lessThanEqual(glm::min(a, b), hi)) &&
               glm::all(glm::greaterThanEqual(glm::max(a, b), lo));
    }
    struct LocalRoad {
        glm::dvec2 a, b;
        bool major, dirt;
        bool pass=false;
        double lanes=0.;
        template<class Line>
        void draw(double mpp,const Line& line) const {
            const auto colour=pass ? mapkey::kPass : mapkey::roadColour(major,dirt);
            if (lanes<=0. || mpp>=5.) {
                line(a,b,mapkey::roadWidth(major),colour);
                return;
            }
            const auto d=glm::normalize(b-a);
            const auto offset=glm::dvec2(-d.y,d.x)*lanes;
            const auto width=std::clamp(float(3.2/mpp),1.f,2.5f);
            for (double side:{-1.,1.}) line(a+side*offset,b+side*offset,width,colour);
        }
    };
    struct LocalRoads {
        glm::dvec2 lo{1e9}, hi{-1e9};
        std::vector<LocalRoad> segments;
    };
    LocalRoads localRoads_;
    std::future<LocalRoads> roadsPending_;

    void updateRoads(glm::dvec2 centre, glm::dvec2 half) {
        if (roadsPending_.valid() && roadsPending_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            localRoads_ = roadsPending_.get();
        const glm::dvec2 lo = centre - half, hi = centre + half;
        if (roadsPending_.valid() ||
            (glm::all(glm::greaterThanEqual(lo, localRoads_.lo + 65.0)) &&
             glm::all(glm::lessThanEqual(hi, localRoads_.hi - 65.0)))) return;
        roadsPending_ = std::async(std::launch::async, [plan = &plan_, lo = lo - 180.0, hi = hi + 180.0] {
            LocalRoads result{lo, hi, {}};
            const auto view = plan->roadsNear(lo, hi);
            for (const auto& ref : view.roads) {
                const auto& road = *ref.road;
                if (road.highwayRoute() || road.kind==town::RoadKind::Ring) continue;
                for (std::size_t i = 1; i < road.pts.size(); ++i) {
                    const auto a = road.pts[i - 1], b = road.pts[i];
                    if (intersects(a, b, lo, hi))
                        result.segments.push_back({a, b, !road.dirt && road.width>=6. && road.kind != town::RoadKind::Street, road.dirt, town::mountainRoad(road),
                                                   town::esplanade::divided(road) && glm::distance(a,b)>.1 ? town::esplanade::travel(road) : 0.});
                }
            }
            for (const auto& track : plan->tracks()) {
                if (!intersects(track.lo, track.hi, lo, hi)) continue;
                const bool dirt=town::dirtTrack(*plan,track);
                for (std::size_t k = 1; k < track.pts.size(); ++k)
                    if (intersects(track.pts[k - 1], track.pts[k], lo, hi))
                        result.segments.push_back({track.pts[k - 1], track.pts[k], false, dirt});
            }
            return result;
        });
    }

    town::PendingMapIndex index_;
    MapShortcut shortcuts_;
};

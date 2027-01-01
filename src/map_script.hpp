#pragma once

#include "game.hpp"
#include "gen/car.hpp"
#include "seat_frame.hpp"
#include "options.hpp"

#include <chrono>
#include <cstdio>

inline void openScriptedMap(Game& game, const Options& opt, float acted) {
    if (opt.act != "map" || acted <= 1.0f || game.map.open()) return;
    const auto& metros = game.world.plan().metro().metros();
    if (opt.view=="battle-horizon" && game.battle.site()) {
        auto lo=game.battle.site()->centre,hi=lo;
        for (auto& site:game.battle.sites()) {
            lo=glm::min(lo,site.centre);
            hi=glm::max(hi,site.centre);
        }
        const double span=std::max(hi.y-lo.y,hi.x-lo.x)*1.48;
        return game.map.toggle((lo+hi)*.5+glm::dvec2(0.,span*.044),span);
    }
    if (opt.view.starts_with("battle-") && game.battle.site()) return game.map.toggle(game.battle.site()->centre,1500.);
    if (opt.view=="old-grid") for (const auto& c:metros)
        if (c.areas.empty() && town::province::cell(c.centre)==game.world.plan().frame().province)
            return game.map.toggle(c.centre,6400.);
    if (opt.view=="coastal-town" || opt.view=="coastal-village" || opt.view=="coastal-city") {
        const auto& plan=game.world.plan();
        const auto& walks=plan.waterfronts();
        for (unsigned id=0;id<walks.size();++id) if (const auto* walk=walks.ocean(id);walk && walk->boulevard()) {
            const auto& s=walk->ring[walk->ring.size()/2];
            if (town::province::cell(s.at)==plan.frame().province)
                return opt.view=="coastal-city" ? game.map.toggle(s.edge(1800.),5900.) :
                    game.map.toggle(s.edge(220.),opt.view=="coastal-town" ? 1140. : 620.);
        }
    }
    if (opt.view=="valley-ice") return game.map.toggle({-3733600.,4242648.},83000.);
    if (opt.view=="alpine-crest") return game.map.toggle({-3891919.,4276612.},168000.);
    if (opt.view=="alpine-village") return game.map.toggle({1983624.9,-475692.5},66000.);
    if (opt.view.starts_with("abandoned-")) return game.map.toggle(game.at(),950.);
    if (opt.view.starts_with("esplanade")) return game.map.toggle(game.at(),365.);
    if (opt.view.starts_with("gun-")) return game.map.toggle(game.at(),490.);
    if (opt.view == "fuel") return game.map.toggle(game.at(),900.);
    if (opt.view == "port-terminal") return game.map.toggle(game.at(),3200.);
    if (opt.view == "county-village") return game.map.toggle(game.at(), 3200.0);
    if (opt.view == "outer-coast") return game.map.toggle({}, 5900000.0);
    if (opt.view == "airbase" || opt.view == "pilot") {
        for (const auto& field : game.world.plan().airfields())
            if (field.military) return game.map.toggle(field.gate(), opt.view == "pilot" ? 2800.0 : 36000.0);
    }
    if (opt.view == "ridge-country" || opt.view == "lake-country" || opt.view == "country-lane") game.map.toggle(game.at(), 19500.0);
    else if (metros.empty() || opt.view == "megacity-boundary") game.map.toggle(game.at());
    else game.map.toggle(metros.front().centre, metros.front().radius * 2.45);
}


struct MapScript {
    enum class Step { Start, Select, Click, Arrive, Done };
    Step step = Step::Start;
    glm::dvec2 target{};
    using Clock = std::chrono::steady_clock;
    Clock::time_point opened{};
    int frames = 0;
    bool reported = false;
    int remaining = 0;

    static int placeSelection(const Options& opt) {
        if (opt.view=="hill-pass" || opt.view=="summit-road" || opt.view=="quarry") return 1;
        return opt.view == "airport-gate" ? 1 : opt.view == "runway-approach" ? 2 : 0;
    }

    double elapsedMs() const {
        return std::chrono::duration<double,std::milli>(Clock::now()-opened).count();
    }

    unsigned destination=0;
    glm::dvec2 expected{};
    std::optional<glm::dvec3> drivenArrival;
    double worstSeatGap=0.;
    int seatFrames=0;

    void checkDriver(Play& play) {
        if (!play.controllable()) return;
        if (!play.driving()) { worstSeatGap=1.e9; return; }
        if (!drivenArrival) drivenArrival=play.travelPosition();
        const auto* car=play.car();
        const auto frame=SeatFrame(*car,play.world().alpha());
        glm::dvec3 driver;
        std::vector<glm::mat4> joints;
        if (!play.body(driver,joints)) { worstSeatGap=1.e9; return; }
        const auto gap=glm::distance(frame.at(gen::carCabin(car->spec().model).seat),driver);
        if (!std::isfinite(gap)) { worstSeatGap=1.e9; return; }
        worstSeatGap=std::max(worstSeatGap,gap);
        ++seatFrames;
    }

    static glm::dvec2 benchmarkPoint(const town::RegionFrame& frame,bool city) {
        using namespace town::province;
        // Launch from a distant province to time the approach back home.
        auto key=startingWindow(frame).province;
        const auto nearby=[&](Key tile) {
            return glm::all(glm::lessThanEqual(glm::abs(tile-frame.province),Key(1)));
        };
        if (nearby(key)) key=nearby({15,0}) ? Key(-15,0) : Key(15,0);
        const auto corner=centre(key)+Point(.5*span-2000.);
        if (!city) return corner;
        const auto land=terrainBase(frame);
        Point focus=corner;
        int best=0;
        for (int j=-2;j<=2;++j) for (int i=-2;i<=2;++i) {
            const auto tile=key+Key(i,j);
            if (nearby(tile)) continue;
            const auto area=survey(land,tile,false);
            for (const auto& place:area.settlements)
                if (place.population>best) best=place.population,focus=place.centre;
        }
        return focus;
    }

    void atlas(Game& game,const Options& opt,float acted) {
        const bool aimed=opt.act=="atlas-local-city" || opt.act=="atlas-local-corner";
        auto& io=ImGui::GetIO();
        const auto& frame=game.world.plan().frame();
        switch (step) {
            case Step::Start:
                if (acted<1.f) return;
                opened=Clock::now();
                destination=(opt.act.starts_with("atlas-local") || opt.act=="atlas-rescue") ? frame.id : frame.desert() ? 0u : town::kDesertRegion;
                if (opt.act=="atlas-continent" || opt.act=="atlas-pass") {
                    game.map.toggle({},town::kChartSpan*.96);
                    step=Step::Select;
                    return;
                }
                if (aimed) {
                    expected=benchmarkPoint(frame,opt.act=="atlas-local-city");
                    game.map.toggle(expected,1100000.);
                    step=Step::Select;
                    return;
                }
                game.map.toggle(game.at(),1.95*frame.bounds.mapHalf());
                if (opt.act=="atlas-coast") io.AddKeyEvent(ImGuiKey_G,true);
                else io.AddMouseWheelEvent(0,-12);
                step=Step::Select;
                return;
            case Step::Select: {
                if (!game.map.worldOpen() || !game.map.captureReady()) return;
                std::printf("World chart ready from region %u in %.1f ms\n",frame.id+1,elapsedMs());
                if (opt.act=="atlas" || opt.act=="atlas-continent") { step=Step::Done; return; }
                if (opt.act=="atlas-pass") {
                    auto marker=game.map.passCursor();
                    if (!marker) return;
                    target=*marker;
                    auto hit=game.map.atlasPoint(target);
                    expected=hit.local;
                    destination=hit.region;
                    io.AddMousePosEvent(float(target.x+2.),float(target.y+2.));
                    step=Step::Click;
                    return;
                }
                io.AddKeyEvent(ImGuiKey_G,false);
                const town::atlas::Projection map(town::planet(game.seed),{io.DisplaySize.x,io.DisplaySize.y});
                target=map.centre[destination];
                if (opt.act=="atlas-coast") target=glm::round(target);
                if (opt.act=="atlas-rescue") {
                    target=glm::round(target+glm::dvec2(map.radius*.95));
                    expected=game.map.atlasPoint(target).local;
                }
                if (aimed) target=glm::dvec2(io.DisplaySize.x,io.DisplaySize.y)*.5;
                else if (opt.act=="atlas-local") {
                    const auto terrain=town::province::terrainBase(frame);
                    const auto centre=target;
                    for (int j=0;j<800;++j) {
                        const double angle=j*2.399963;
                        target=glm::round(centre+glm::dvec2(std::cos(angle),std::sin(angle))*(map.radius*(.38+.00064*j)));
                        const auto clicked=game.map.atlasPoint(target);
                        expected=clicked.local;
                        if (clicked.region==frame.id && terrain.ground(expected)>10. &&
                            glm::distance(expected,game.at())>3800000.) break;
                    }
                }
                if (opt.act=="atlas-travel") {
                    target=glm::round(target+glm::dvec2(4.,-3.));
                    expected=(target-map.centre[destination])*(town::kChartSpan/(2.*map.radius));
                }
                io.AddMousePosEvent(float(target.x),float(target.y));
                step=Step::Click;
                return;
            }
            case Step::Click:
                if (opt.act=="atlas-coast") {
                    io.AddMousePosEvent(float(target.x),float(target.y));
                    const auto steps=std::ceil(std::log(9600./game.map.scale())/std::log(.8));
                    io.AddMouseWheelEvent(0,float(std::max(1.,steps)));
                }
                else io.AddMouseButtonEvent(ImGuiMouseButton_Right,true);
                step=Step::Arrive;
                return;
            case Step::Arrive:
                if (opt.act!="atlas-coast") io.AddMouseButtonEvent(ImGuiMouseButton_Right,false);
                if (opt.act=="atlas-rescue") {
                    if (reported) {
                        if (game.play.atAirTicket()) step=Step::Done;
                        return;
                    }
                    if (!game.play.swimming() || !game.play.settled()) return;
                    const auto p=game.play.travelPosition();
                    const auto error=glm::distance(glm::dvec2(p.x,p.z),expected);
                    std::printf("Offshore click error %.3f m, swimming on chart %u\n",error,frame.id+1);
                    if (error>2. || frame.id!=destination || !town::travel::needsRemoteRespawn(game.world.plan())) return;
                    reported=true;
                    game.play.hurtPlayer(1.f);
                    return;
                }
                if (opt.act=="atlas-pass") {
                    if (frame.id!=destination || frame.province!=town::province::cell(expected)) return;
                    const auto p=game.play.travelPosition();
                    const auto error=glm::distance(glm::dvec2(p.x,p.z),expected);
                    if (error>1.) return;
                    const auto passes=town::MapPasses(game.world.plan());
                    if (!passes.under(expected,.1)) return;
                    std::printf("Scenic pass arrival on chart %u, error %.3f m\n",frame.id+1,error);
                }
                if (opt.act=="atlas-travel" && frame.id!=destination) return;
                if (opt.act.starts_with("atlas-local") && frame.province!=town::province::cell(expected)) return;
                step=Step::Done;
                return;
            case Step::Done: return;
        }
    }

    void update(Game& game, const Options& opt, float acted) {
        if (opt.act.starts_with("atlas")) {
            atlas(game,opt,acted);
            if (opt.mission>=0 && step==Step::Done && (opt.act.starts_with("atlas-local") || opt.act=="atlas-travel"))
                checkDriver(game.play);
            return;
        }
        const int presses=placeSelection(opt);
        const bool highest=opt.view=="summit-road";
        const bool mountain=opt.view=="hill-pass" || highest;
        const bool quarry=opt.view=="quarry";
        const auto key=quarry ? ImGuiKey_Q : mountain ? ImGuiKey_P : ImGuiKey_J;
        if (opt.act != "map-travel" && !(presses && opt.act == "map")) {
            if (opt.act=="map" && !game.map.open() && acted>1.f) {
                opened = Clock::now();
                openScriptedMap(game,opt,acted);
                std::printf("map opened with landmark index in %.3f ms\n",elapsedMs());
            }
            return;
        }
        auto& io = ImGui::GetIO();
        switch (step) {
            case Step::Start:
                if (acted < 1.0f) return;
                if (presses) {
                    const auto& plan = game.world.plan();
                    auto places=town::MapPlaces(plan);
                    if (quarry) {
                        const auto* site=places.quarries.cycle(game.at());
                        if (!site) return;
                        target=town::MapQuarries::entry(*site);
                        expected=town::MapQuarries::focus(*site);
                    } else if (mountain) {
                        auto* pass=places.passes.cycle(game.at(),highest);
                        if (!pass) return;
                        target=pass->at;
                    } else {
                        const auto& fields=places.largeAirports;
                        if (fields.empty()) return;
                        target=plan.airfields()[fields[(presses-1)%fields.size()]].gate();
                    }
                    opened = Clock::now();
                    game.map.toggle(game.at());
                    std::printf("map opened with landmark index in %.3f ms\n",elapsedMs());
                    remaining = presses;
                    if (highest) io.AddKeyEvent(ImGuiMod_Shift,true);
                    io.AddKeyEvent(key, true);
                    step = Step::Select;
                    return;
                }
                if (const auto bases=town::MapPlaces(game.world.plan()).bases; !bases.empty()) {
                    target = game.world.plan().airfields()[bases.front()].gate();
                    game.map.toggle(game.at());
                    io.AddKeyEvent(ImGuiMod_Shift, true);
                    io.AddKeyEvent(ImGuiKey_A, true);
                    step = Step::Select;
                    return;
                }
                return;
            case Step::Select:
                if (presses) {
                    io.AddKeyEvent(key, false);
                    if (highest) io.AddKeyEvent(ImGuiMod_Shift,false);
                    step = --remaining == 0 && opt.act == "map" ? Step::Done : Step::Click;
                    return;
                }
                io.AddKeyEvent(ImGuiKey_A, false);
                io.AddKeyEvent(ImGuiMod_Shift, false);
                step = Step::Click;
                return;
            case Step::Click: {
                if (remaining > 0) {
                    io.AddKeyEvent(key, true);
                    step = Step::Select;
                    return;
                }
                if (!game.map.captureReady()) return;
                const auto offset=quarry ? (target-expected)/game.map.scale() :
                    glm::dvec2(presses ? 6. : 0.,presses && !mountain ? 4. : 0.);
                io.AddMousePosEvent(io.DisplaySize.x*.5f+float(offset.x),io.DisplaySize.y*.5f+float(offset.y));
                io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
                step = Step::Arrive;
                return;
            }
            case Step::Arrive:
                io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
                if (game.map.open()) return;
                step = Step::Done;
                return;
            case Step::Done: return;
        }
    }

    bool ready(const Game& game, const Options& opt) {
        if (opt.act=="patrol-map") return game.map.captureReady() && !game.play.policeBlips().empty();
        if (opt.act=="atlas-rescue") return step==Step::Done;
        if (opt.act.starts_with("atlas")) return step==Step::Done && (opt.act=="atlas-travel" || opt.act=="atlas-pass" || opt.act.starts_with("atlas-local") || game.map.captureReady());
        if (opt.act == "map-travel") return step == Step::Done;
        if (opt.act != "map") return true;
        if (!game.map.open()) return false;
        if (++frames == 1) std::printf("map first frame with landmarks %.1f ms\n",elapsedMs());
        if (placeSelection(opt) && step != Step::Done) return false;
        if (!game.map.captureReady()) return false;
        if (!reported) std::printf("map tiles and local roads ready in %d frames, %.1f ms\n",frames,elapsedMs());
        reported=true;
        return true;
    }

    bool verify(const Game& game, const Options& opt) const {
        if (opt.act=="patrol-map") {
            std::printf("Patrol map, %zu active contacts\n",game.play.policeBlips().size());
            return game.map.captureReady() && !game.play.policeBlips().empty();
        }
        if (opt.act=="shop") return game.shop.open() && game.play.inArmoury(true);
        if (opt.act=="fly-hold") {
            const auto* aircraft=game.play.plane();
            if (!aircraft || aircraft->heli() || !aircraft->flightHold()) return false;
            const auto v=aircraft->velocity();
            std::printf("Autopilot at %.1f km/h, vertical speed %.3f m/s, bank %.3f\n",
                        3.6*glm::length(v),v.y,aircraft->body(1.f)[0].y);
            return std::abs(v.y)<.12f;
        }
        if (opt.view=="province-crossing") {
            const auto& f=game.world.plan().frame();
            const auto start=town::province::startingWindow(f);
            std::printf("Road crossing arrived in (%d,%d) on chart %u\n",f.province.x,f.province.y,f.id+1);
            return f.streaming && f.province==start.province+glm::ivec2(1,0) && f.id==opt.region.value_or(0u);
        }
        if (opt.view=="ocean-crossing") {
            const unsigned origin=opt.region.value_or(0u);
            const auto target=town::locate(town::planet(opt.seed)[origin],{town::kChartSpan*.5+14.,35.});
            const auto id=game.world.plan().frame().id;
            std::printf("Open ocean from chart %u to %u, expected %u\n",origin+1,id+1,target.region+1);
            return id==target.region;
        }
        if (opt.act=="atlas-rescue") {
            const auto& f=game.world.plan().frame();
            return reported && step==Step::Done && f.id==destination &&
                f.province==town::province::startingWindow(f).province && game.play.atAirTicket() && game.play.health()==1.f;
        }
        if (opt.act=="atlas-travel" || opt.act=="atlas-pass" || opt.act.starts_with("atlas-local")) {
            if (opt.mission>=0) {
                if (!game.play.driving() || !drivenArrival || seatFrames<2) return false;
                std::printf("Driver over %d frames, maximum seat error %.6f m, motion since arrival %.2f m\n",
                            seatFrames,worstSeatGap,glm::distance(*drivenArrival,game.play.travelPosition()));
                if (worstSeatGap>=.001) return false;
            }
            const auto p=drivenArrival.value_or(game.play.travelPosition());
            const auto error=glm::distance(glm::dvec2(p.x,p.z),expected);
            std::printf("World chart %u, click %.2f %.2f, arrived %.2f %.2f, error %.3f m\n",
                        destination+1,expected.x,expected.y,p.x,p.z,error);
            return step==Step::Done && game.world.plan().frame().id==destination &&
                   !game.map.open() && !game.play.atAirTicket() && error<2.;
        }
        if (opt.act=="atlas-coast") {
            const auto p=game.map.atlasPoint(target);
            std::printf("Wheel at %.0f %.0f, chart %u, offset %.0f m, scale %.1f m/px\n",target.x,target.y,
                        p.region+1,glm::length(p.local),game.map.scale());
            return step==Step::Done && game.map.worldOpen() && p.region==destination &&
                game.map.scale()<14500. && glm::length(p.local)<game.map.scale()*6.;
        }
        if (opt.act.starts_with("atlas")) return step==Step::Done && game.map.worldOpen();
        if (opt.act != "map-travel") return true;
        const double error = glm::distance(target, game.at());
        std::printf("map travel landing error %.3f m, map open %d\n", error, int(game.map.open()));
        return step == Step::Done && !game.map.open() && error < 0.5;
    }
};

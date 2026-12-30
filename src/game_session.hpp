#pragma once
#include "png.hpp"
#include "flyover.hpp"
#include "game.hpp"
#include "transport_view.hpp"
#include "battle_view.hpp"
#include "showroom_view.hpp"
#include "gen/airfield.hpp"
#include "terrain_outer.hpp"
#include "rural_surface.hpp"
#include "crosstown.hpp"
#include "missions/generate.hpp"
#include "options.hpp"
#include "landscape_map.hpp"
#include "showcase_view.hpp"
#include "urban_view.hpp"
#include "settlement_view.hpp"
#include "country_view.hpp"
#include <algorithm>
#include <chrono>
#include <future>
inline bool savePlanMaps(const Options& opt, const town::RegionFrame& frame) {
    constexpr double kTownMapHalf = 8192.0;
    const town::Plan plan(frame);
    if (opt.watersheds)
        return writeRgbPng(opt.map, 1024, 1024, town::watershedMap(plan.island(), 1024).data());
    std::vector<std::uint8_t> rgb = town::debugMap(plan, 1024, kTownMapHalf);
    missions::mapMissions(missions::generateMissions(plan), rgb, 1024, kTownMapHalf);
    const std::vector<std::uint8_t> region = town::debugMap(plan, 1024, 2.0 * kTownMapHalf);
    const std::vector<std::uint8_t> world = town::debugMap(plan, 1024);
    const std::size_t dot = opt.map.rfind('.');
    const auto named = [&](const char* tag) {
        return opt.map.substr(0, dot) + tag + (dot == std::string::npos ? "" : opt.map.substr(dot));
    };
    return writeRgbPng(opt.map, 1024, 1024, rgb.data()) && writeRgbPng(named("-region"), 1024, 1024, region.data()) &&
           writeRgbPng(named("-world"), 1024, 1024, world.data());
}
inline void streamWorld(World& world, Renderer& renderer, const Camera& camera, bool warming) {
    const std::size_t budget = (warming ? 16u : 4u) << 20;                         
    const glm::dvec3 eye = camera.precisePosition();
    const glm::dvec2 at(eye.x, eye.z);
    const double aboveGround = eye.y - std::max(0.0, world.island().ground(at));
    World::Changes changes = world.update(at, budget, warming, aboveGround,
        [&renderer](grid::CellCoord cell) { return renderer.cellCoverageComplete(cell); }, renderer.drawDistanceScale());
    std::sort(changes.farUploads.begin(), changes.farUploads.end(),
              [](const FarMesh& a, const FarMesh& b) { return a.tile.level > b.tile.level; });
    std::sort(changes.farEvictions.begin(), changes.farEvictions.end(),
              [](const world::FarTile& a, const world::FarTile& b) { return a.level > b.level; });
    for (const FarMesh& m : changes.farUploads) renderer.uploadFar(m.tile, m.mesh, m.changed || bool(m.ruins));
    for (const world::FarTile& t : changes.farEvictions) renderer.evictFar(t.key());
    for (const grid::CellCoord c : changes.evictions) renderer.evictCell(c);
    for (CellMesh& m : changes.uploads)
        renderer.uploadCell(m.cell, m.lod, std::move(m.mesh), std::move(m.plants), m.replacesFar, !warming, m.replaySwap);
    renderer.stream(budget, double(SDL_GetTicks()) / 1000.0, at, float(aboveGround));
}
struct MetroCrossing { glm::dvec2 at, into; };
inline std::optional<MetroCrossing> metroCrossing(const town::Plan& plan, glm::dvec2 centre) {
    const glm::dvec2 anchor = centre + glm::dvec2(4800.0, -4400.0);
    const auto layout = town::layoutAt(anchor);
    std::optional<MetroCrossing> crossing;
    double best = 1e18;
    for (int z = -2; z <= 2; ++z)
        for (int x = -2; x <= 2; ++x)
            for (const auto& road : town::metroSeams(plan, layout + glm::ivec2(x, z))) {
                const auto seam = road.pts.front();
                const double distance = glm::distance(seam, anchor);
                if (distance >= best) continue;
                crossing = MetroCrossing{seam, glm::normalize(road.pts.back() - seam)};
                best = distance;
            }
    return crossing;
}
inline glm::vec3 skylineEye(const town::Plan& plan, glm::dvec2 seam, glm::dvec2 centre, float height) {
    const glm::dvec2 outward = glm::normalize(seam - centre);
    const double focusY = plan.island().ground(seam) + 40.0;
    double best = -1e18;
    glm::vec3 result{};
    for (int i = -4; i <= 4; ++i) {
        const double a = .35 * i;
        const glm::dvec2 direction = outward * std::cos(a) + glm::dvec2(-outward.y, outward.x) * std::sin(a);
        const auto eye = seam + direction * 3100.0;
        const double eyeGround = plan.island().ground(eye);
        const double eyeY = std::max(focusY + height, eyeGround + 250.0);
        double score = -std::abs(i) - .02 * (eyeY - focusY - height);
        for (int j = 1; j < 12; ++j) {
            const double t = j / 12.0;
            const auto p = glm::mix(seam, eye, t);
            const double clearance = glm::mix(focusY, eyeY, t) - plan.island().ground(p);
            score -= .1 * std::max(0.0, 60.0 - clearance);
        }
        if (score <= best) continue;
        best = score;
        result = {float(eye.x), float(eyeY - eyeGround), float(eye.y)};
    }
    return result;
}
inline views::View regionalView(const Game& game, const views::View& view, Game* stage=nullptr) {
    const std::string_view name = view.name;
    if (name.starts_with("market-") || name.starts_with("square-") || name.starts_with("apartment")) return views::townStreet(view,game.world.plan());
    if (const auto scene=views::transportView(view,game.world.plan())) return *scene;
    const auto absolute=[&](glm::dvec2 p,double altitude) {
        return glm::vec3(p.x,altitude-game.world.island().ground(p),p.y);
    };
    if (name=="ocean-crossing") return {view.name,absolute({town::kChartSpan*.5+14.,35.},180.),absolute({town::kChartSpan*.5+500.,35.},90.),view.fov};
    if (name=="default" && game.world.island().planetary() && !game.world.plan().towns().empty()) {
        auto focus=game.world.plan().startCentre();
        if (const auto site=weapons::starter(game.world.plan())) focus=site->spawn;
        const double h=game.world.island().ground(focus);
        return {view.name,absolute(focus+glm::dvec2(-16.,19.),h+14.),absolute(focus,h+3.),view.fov};
    }
    if (name=="crosstown") if (const auto p=town::crosstown::diamondCentre(game.world.plan().roads())) {
        const double h=game.world.island().ground(*p);
        return {view.name,absolute(*p+glm::dvec2(280.,310.),h+345.),absolute(*p,h),view.fov};
    }
    if (name=="hill-pass")
        return {view.name,absolute({-31939.77,40438.48},138.16),absolute({-31900.81,40286.39},80.16),view.fov};
    if (name=="upland-pass")
        return {view.name,absolute({-956814.54,297534.57},633.96),absolute({-956662.31,297496.16},575.96),view.fov};
    if (name=="far-peaks")
        return {view.name,absolute({-1381987.5,206752.87},3830.),absolute({-1380224.,210784.},3340.),view.fov};
    if (name=="hub-crossing" || name=="hub-apron")
        for (auto& a:game.world.plan().airfields()) if (a.widebodyAirport()) {
            const bool high=name=="hub-crossing";
            const auto eye=high ? a.at(880.,-1140.) : a.at(1250.,720.);
            const auto focus=high ? a.at(-180.,-75.) : a.at(335.,55.);
            return {view.name,absolute(eye,a.height+(high ? 875. : 475.)),absolute(focus,a.height),view.fov};
        }
    if (name.starts_with("showroom")) return views::showroomView(view,game.world.plan(),stage);
    if (name.starts_with("battle-")) return views::battleView(view,game,stage);
    if (name.starts_with("canopy-")) return views::groveView(view,game.world.plan(),nullptr);
    if (name.starts_with("fire-")) return views::fireView(view,game.world.plan(),stage);
    if (views::workplaceView(name)) return views::workplaceEntrance(view, game.world.plan());
    if (name == "base-equipment" && !game.play.weaponTables().empty())
        return views::equipmentView(view, game.play.weaponTables().front(), game.world.island());
    if (name=="villa-lawn" || name=="pool" || name=="patio" || name=="terrace" || name.starts_with("costa") ||
        name=="bench" || name.starts_with("landmark") || name=="estate" || name=="grand-estate" || name=="grand-hall" ||
        name.starts_with("auto-") || name.starts_with("port-") || name=="distant-town" || name=="distant-airport" || name=="runway-approach" || name=="hillside" || name=="hillside-road" || name=="hillside-far" || name=="fuel" || name=="sandwiches" || name=="airport-counter" || name=="airport-carts" || name=="parcels" || name=="loading-yard" || name=="front-walk" || name=="waterfront" || name=="outer-suburb" || name=="airport-gate" || name=="base-gate" || name=="airport-city" || name=="inland-city" || name=="inland-suburb")
        return views::settlementView(view,game.world.plan());
    if (name == "interchange" || name == "underpass") return views::interchange(view,game.world.plan());
    if (name == "intercity-road" || name == "intercity-air") return views::intercityRoad(view, game.world.plan(), name == "intercity-air");
    if (name == "country-lane" || name == "forest-flight" || name == "county-village") return views::countryLane(view, game.world.plan());
    if (name == "ridge-country") return views::ridgeCountryView(view, game.world.island());
    if (views::siteCamera(name)) return views::siteView(view,game.world.plan());
    if (name.starts_with("lake-cottage")) return views::lakeCottageView(view, game.world.plan());
    if (name == "lake-country") return views::lakeCountryView(view, game.world.island(), game.world.plan().lake());
    if (name.starts_with("mountain-")) return views::mountainView(view, game.world.island());
    if (name.starts_with("river-")) return views::riverView(view, game.world.plan());
    if (name == "crop-rows") return views::cropRowsView(view, game.world.plan());
    if (name == "warehouse-seam") return views::warehouseView(view, game.world.plan());
    auto at = view;
    const bool dock = name == "docks" || name == "ships";
    if (dock || name == "marina" || name == "motorboat" || name == "sailboat") {
        for (const town::Harbour& h : game.world.plan().harbours()) {
            if (h.terminal() != dock) continue;
            const auto pose = [&](glm::vec3 local) {
                const auto p = h.at(local.x, local.z);
                return glm::vec3(float(p.x), local.y - float(game.world.island().ground(p)), float(p.y));
            };
            at.pos = pose(at.pos);
            at.target = pose(at.target);
            break;
        }
    }
    if (name == "mall" || name == "parking" || name == "station-parking" || name == "garage" || name == "garage-deck") {
        const town::Plot* lot = nullptr;
        double best = 1e18;
        for (const auto& plot : game.world.plan().plots()) {
            const auto need = name == "parking" ? town::ParkingUse::Surface
                            : name == "station-parking" ? town::ParkingUse::Station : town::ParkingUse::Garage;
            if (name == "mall" ? plot.site != town::PublicSite::Mall : plot.parking != need) continue;
            const double d = glm::dot(plot.centre, plot.centre);
            if (d < best) best = d, lot = &plot;
        }
        if (lot) {
            const auto pose = [&](glm::vec3 local) {
                const auto p = lot->centre + double(local.x) * lot->right() + double(local.z) * lot->front;
                return glm::vec3(float(p.x), local.y, float(p.y));
            };
            at.pos = pose(at.pos);
            at.target = pose(at.target);
        }
    }
    if (const auto& station=game.world.plan().station(); name=="newsroof" && station) {
        const auto p=station->pad(), eye=p-station->right()*2.7-station->front*.6;
        return {view.name,{float(eye.x),10.1f,float(eye.y)},{float(p.x),10.f,float(p.y)}};
    }
    if (name == "pilot" || name == "business-jet" || name == "base-barracks" || name == "attack-heli") {
        for (const auto& a : game.world.plan().airfields()) {
            if (name == "business-jet" ? !a.businessJet : !a.military) continue;
            const auto pose = [&](glm::vec3 local) {
                const auto p = a.at(local.x, local.z);
                return glm::vec3(float(p.x), float(a.height + local.y - game.world.island().ground(p)), float(p.y));
            };
            const auto h = gen::hangarOf(a);
            if (name == "attack-heli") {
                const auto p = gen::attackStand(a);
                const auto eye = p + glm::dvec2(-a.side.y,a.side.x)*4.65 - a.side*5.;
                return {view.name,{float(eye.x),2.35f,float(eye.y)},{float(p.x),1.35f,float(p.y)}};
            }
            if (name == "pilot") {
                const auto p = gen::aircraftStand(a);
                const auto d = gen::craftSpec(gen::Craft::Fighter).door;
                const auto eye = p + glm::dvec2(-a.side.y,a.side.x)*double(d.x) - a.side*double(d.z);
                return {view.name,{float(eye.x),1.7f,float(eye.y)},{float(p.x),2.f,float(p.y)}};
            } else if (a.military) {
                at.pos = pose(at.pos + glm::vec3(0, 0, float(a.apronTo())));
                at.target = pose(at.target + glm::vec3(0, 0, float(a.apronTo())));
            } else {
                const glm::vec3 plane(float(h.u), 0.0f, float((h.front + h.back) * .5 + 1.0));
                at.pos = pose({float(h.u + 4.0), 2.15f, float(h.front - 1.8)});
                at.target = pose(plane + glm::vec3(0, 1.75f, -1.5f));
            }
            break;
        }
    }
    if (name == "continent") {
        const auto& land = game.world.island();
        const auto inland = -land.beachDir();
        const glm::dvec2 side(-inland.y, inland.x);
        const auto eye = land.mainCentre() + inland * 90000.0 + side * 96000.0;
        const auto target = land.mainCentre() + inland * 176000.0;
        at.pos = {float(eye.x), view.pos.y, float(eye.y)};
        at.target = {float(target.x), view.target.y, float(target.y)};
    }
    if (name == "outer-coast") {
        const auto& land = game.world.island();
        const auto inland = -land.beachDir();
        const glm::dvec2 cross(-inland.y, inland.x);
        const auto centre = land.mainCentre() + inland * 230000.0;
        double bound = 105000.0;
        while (bound < 170000.0 && land.shore(centre + cross * bound) > 0.0) bound += 500.0;
        const auto from = centre + cross * (bound + 1800.0) - inland * 1800.0;
        const auto to = centre + cross * (bound - 4100.0) + inland * 1700.0;
        at.pos = {float(from.x), 1200.0f, float(from.y)};
        at.target = {float(to.x), 180.0f, float(to.y)};
    }
    if (views::officeView(name) || name=="house-stairs" || name=="doorway" || name=="house-doorway")
        return views::entranceView(view,game.world.plan());
    const auto& plan = game.world.plan();
    if (name == "showcase-shops" && plan.showcase() == town::Showcase::Industry)
        return showcaseShopView(plan, view);
    if (name == "farm-track") {
        const glm::dvec2 anchor(view.pos.x, view.pos.z);
        double best = 1e18;
        for (const auto& track : plan.tracks()) if (town::dirtTrack(plan,track))
            for (std::size_t k = 1; k < track.pts.size(); ++k) {
                const auto a = track.pts[k - 1], b = track.pts[k];
                if (glm::distance(a, b) < 30.0) continue;
                const auto mid = (a + b) * 0.5;
                const double distance = glm::distance(anchor, mid);
                if (distance >= best) continue;
                const auto d = glm::normalize(b - a);
                const auto eye = mid - d * 6.5 + 2.8 * glm::dvec2(-d.y, d.x), aim = mid + d * 14.0;
                at.pos = {float(eye.x), view.pos.y, float(eye.y)};
                at.target = {float(aim.x), view.target.y, float(aim.y)};
                best = distance;
            }
    }
    if (name == "sports-pitch" || name == "grass-park") for (const auto& park : plan.parks()) if (park.pitch) {
            const auto eye = *park.pitch - park.along * (name == "grass-park" ? 29. : 35.) + glm::dvec2(-park.along.y, park.along.x) * 16.;
            return {at.name, {float(eye.x), name == "grass-park" ? 1.45f : 42.f, float(eye.y)},
                    {float(park.pitch->x), 0.f, float(park.pitch->y)}, at.fov};
        }
    if (const auto parkView = views::metroParkView(at, plan)) return *parkView;
    const auto& metros = plan.metro().metros();
    if ((views::isMegacity(name) || name == "regional-city-street") && !metros.empty()) {
        const auto centre = (name == "regional-city-street" && metros.size() > 2 ? metros[2] : metros.front()).centre;
        const glm::vec3 offset(float(centre.x), 0.0f, float(centre.y));
        at.pos += offset;
        at.target += offset;
        if (name == "megacity-wide") {
            const glm::dvec2 base(view.pos.x, view.pos.z);
            const double elevation = plan.island().ground(centre);
            double best = -1e18;
            for (int i = 0; i < 16; ++i) {
                const double a = 0.392699081698724 * i;
                const glm::dvec2 orbit(base.x * std::cos(a) - base.y * std::sin(a),
                                       base.x * std::sin(a) + base.y * std::cos(a));
                const glm::dvec2 eye = centre + orbit;
                const double eyeGround = plan.island().ground(eye);
                const double eyeY = std::clamp(eyeGround + view.pos.y, eyeGround + 180.0, std::max(eyeGround + 180.0, 1050.0));
                double score = (i == 0 ? 0.2 : 0.0) - 0.03 * std::max(0.0, eyeY - 1050.0);
                for (int j = 1; j <= 10; ++j) {
                    const double along = 0.1 * j;
                    const auto p = centre + orbit * along;
                    const bool built = plan.metro().tile(town::layoutAt(p)) != nullptr;
                    const double ground = plan.island().ground(p);
                    const double clearance = glm::mix(elevation + view.target.y, eyeY, along) - ground;
                    score += (built ? 1.0 : -1.0) - 0.004 * std::abs(ground - elevation);
                    score -= 0.03 * std::max(0.0, 40.0 - clearance);
                }
                if (score <= best) continue;
                best = score;
                at.pos = {float(eye.x), float(eyeY - eyeGround), float(eye.y)};
            }
        }
        if (name == "megacity-boundary" || name == "megacity-skyline")
            if (const auto crossing = metroCrossing(plan, centre)) {
                if (name == "megacity-skyline") {
                    at.pos = skylineEye(plan, crossing->at, centre, view.pos.y);
                    at.target = {float(crossing->at.x), 40.0f, float(crossing->at.y)};
                } else {
                    const auto [seam, into] = *crossing;
                    const auto eye = seam + into * 26.0 + glm::dvec2(-into.y, into.x) * 7.0;
                    const auto target = seam - into * 65.0;
                    at.pos = {float(eye.x), 1.65f, float(eye.y)};
                    at.target = {float(target.x), 1.65f, float(target.y)};
                }
            }
        if (name == "megacity-street" || name == "regional-city-street") {
            float yaw = 0.0f;
            const auto sidewalk = Play::onSidewalk(game.world.plan(), centre, yaw);
            at.pos = {float(sidewalk.x), 1.65f, float(sidewalk.y)};
            at.target = at.pos + glm::vec3(std::sin(yaw) * 55.0f, 0.0f, -std::cos(yaw) * 55.0f);
        }
    }
    return at;
}
inline void reportFarCoverage(const World& world, bool& logged, std::chrono::steady_clock::time_point start) {
    if (logged || !world.farReady()) return;
    logged = true;
    std::printf("far coverage ready %.2f s into initial streaming\n",
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
}
inline void prepareView(Game& game, Renderer& renderer, Camera& camera, const views::View& view,
                        const std::function<void()>& loading) {
    const terrain::Island& island = game.world.island();
    renderer.setLandscape(game.world.plan());
    const People& people = game.people;
    renderer.initCharacters(people.rigs(), people.close(), {}, people.joints(), loading);
    camera = Camera{}; camera.ground = &island;
    camera.travelHalf = game.world.plan().bounds().half() + (island.planetary() ? 50000. : 0.);
    views::placeView(camera,regionalView(game,view,&game),island);
}
inline bool captureScene(const std::string& path, int w, int h, long frame, const World& world,
                         const Renderer& renderer, const Play* play) {
    const auto pixels = readFramePixels(w, h);
    const bool shotOk = !pixels.empty() && writeRgbPng(path, w, h, pixels.data());
    std::printf(shotOk ? "saved %s (%dx%d, frame %ld)\n" : "FAILED to save %s (%dx%d, frame %ld)\n",path.c_str(),w,h,frame);
    if (play && play->crowd())
        std::printf("people %d, ragdolls %d, shots %d, hostile %d\n", play->crowd()->count(), play->crowd()->ragdolls(), play->shotsFired(), play->crowd()->hostiles());
    const World::Stats& ws = world.stats();
    const Renderer::Stats& rs = renderer.stats();
    std::printf("street culling skipped %u triangles (%u occluded), %u prop groups, %u runs\n",rs.streetTriangles,rs.occludedTriangles,rs.streetProps,rs.streetDraws);
    std::printf("cells L0 %d  L1 %d  L2 %d  %.0f MB; drawn %d meshes + %lld plants "
                "%.2f Mtri, shadow %.2f Mtri\n",
                ws.resident[0], ws.resident[1], ws.resident[2],
                double(ws.bytes) / (1 << 20), rs.meshes[0], rs.plants[0],
                double(rs.triangles[0]) * 1e-6,
                double(rs.triangles[1] + rs.triangles[2]) * 1e-6);
    std::printf("gpu opaque scene %.2f ms, clouds %.2f ms, measured passes %.2f ms\n", rs.gpuMs[Renderer::kGpuScene],
                rs.gpuMs[Renderer::kGpuClouds], std::accumulate(rs.gpuMs.begin(), rs.gpuMs.end(), 0.0f));
    if (play && play->insideBuilding()) std::printf("inside building\n");
    return shotOk;
}
inline void playerNumberKey(Play& play, SDL_Keycode key) {
    if (key >= SDLK_1 && key <= SDLK_4 && play.onFoot()) play.selectWeapon(int(key - SDLK_1) + 1);
    else if (key >= SDLK_5 && key <= SDLK_8) play.cameraKey(CarCamera::View(int(key - SDLK_5)));
}
inline void scriptedWalk(const Options& opt, Camera& camera, phys::PlayerInput& input, float acted) {
    if (opt.act == "run" || (opt.act == "enter" && acted > .1f && acted < 1.55f)) input.move = {std::sin(camera.yaw), -std::cos(camera.yaw)};
}
inline void scriptedInteriorView(const Options& opt, const Play& play, Camera& camera, float acted) {
    if (opt.act != "enter" || acted < 1.6f || !play.interior() || !play.insideBuilding()) return;
    const auto& p = *play.interior();
    if (views::workplaceView(opt.view)) return views::showWorkplace(camera, p);
    if (views::officeView(opt.view) && p.shaft) return views::showOffice(camera, p, opt.view);
    if (opt.view=="grand-hall" && p.stairs) {
        const auto middle = p.stairs->centre();
        camera.place(p.world({middle.x+1.85f,p.door.y+1.58f,middle.y+9.f}));
        camera.lookAt(p.world({middle.x,p.door.y+1.45f,middle.y}));
        return;
    }
    if (opt.view=="house-stairs" && p.stairs) {
        const auto& s=*p.stairs;
        const float side=s.centre().x<p.floors.front().bounds.centre().x ? 1.f : -1.f;
        const float x=p.switchback ? s.min.x+s.size().x*.25f : s.centre().x;
        const float z=p.reverse ? s.max.y : s.min.y, sign=p.reverse ? -1.f : 1.f;
        camera.place(p.world({x+side*.36f,p.door.y+1.6f,z-sign*1.22f}));
        camera.lookAt(p.world({x,p.door.y+1.44f,z+sign*2.35f}));
        return;
    }
    const auto& b = p.floors.front().bounds;
    const glm::vec3 at(p.world({glm::mix(b.min.x, b.max.x, .19f), p.door.y + 1.8f,
                               glm::mix(b.min.y, b.max.y, .24f)}));
    camera.lookAt(at);
}
inline void demoCarHit(Play& play, float yaw) {
    play.hurtPlayer(.73f);
    play.knockPlayer({std::sin(yaw) * 7.0f, 3.0f, -std::cos(yaw) * 7.0f});
}
inline void playerWheel(Play& play, Camera& camera, bool playing, float y) {
    if (playing && play.onFoot()) play.cycleWeapon(y > 0.0f ? 1 : y < 0.0f ? -1 : 0);
    else camera.scaleSpeed(y);
}
inline void populateScene(Play& play, const Camera& camera, float dt, bool loading = false) {
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    if (size.y > 0.0f) play.populate(camera, size.x / size.y, dt, loading);
}

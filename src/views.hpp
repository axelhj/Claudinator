#pragma once
#include "camera.hpp"
#include "view_catalogue.hpp"
#include "gen/cell.hpp"
#include "gen/field_mesh.hpp"
#include "lakes.hpp"
#include "plan.hpp"
#include "terrain.hpp"
#include "weapons.hpp"
#include <glm/glm.hpp>
#include <algorithm>
#include <string_view>
#include <vector>
namespace views {
inline bool isMegacity(std::string_view name) { return name == "megacity" || name.starts_with("megacity-"); }
inline std::optional<View> metroParkView(View view, const town::Plan& plan) {
    const std::string_view name(view.name);
    if (!name.starts_with("megacity-parks-")) return std::nullopt;
    const auto& metros = plan.metro().metros();
    const glm::dvec2 centre = metros.empty() ? grid::kTownCentre : metros.front().centre;
    const auto closest = std::min_element(plan.parks().begin(), plan.parks().end(),
        [&](const auto& a, const auto& b) { return glm::distance(a.centre, centre) < glm::distance(b.centre, centre); });
    const glm::dvec2 target = closest == plan.parks().end() ? centre : closest->centre;
    const double distance = name == "megacity-parks-1000km" ? 1000000.0 :
                            name == "megacity-parks-300km" ? 300000.0 :
                            name == "megacity-parks-100km" ? 100000.0 : name == "megacity-parks-10km" ? 10000.0 : 1000.0;
    constexpr double angle = 0.29;
    const auto eye = target + plan.island().beachDir() * (distance * std::cos(angle));
    const double y = plan.island().ground(target) + distance * std::sin(angle) - plan.island().ground(eye);
    view.pos = {float(eye.x), float(y), float(eye.y)};
    view.target = {float(target.x), 0.0f, float(target.y)};
    return view;
}
inline View ridgeCountryView(View view, const terrain::Island& land) {
    glm::dvec2 summit = land.mainCentre();
    double summitHeight = 0.0;
    for (int z = -11; z <= 11; ++z)
        for (int x = -11; x <= 11; ++x) {
            const auto p = land.mainCentre() + glm::dvec2(x, z) * 2300.0;
            if (land.mainShore(p) < 2800.0) continue;
            const double h = land.ground(p);
            if (h > summitHeight) summit = p, summitHeight = h;
        }
    double best = -1e9;
    for (int i = 0; i < 16; ++i) {
        const double angle = 0.392699081698724 * i;
        const auto across = glm::dvec2(std::cos(angle), std::sin(angle)) * 5500.0;
        const auto eye = summit + across;
        if (land.mainShore(eye) < 500.0) continue;
        const double h = land.ground(eye);
        const double middle = land.ground(summit + across * 0.55);
        const double score = -std::abs(h - summitHeight * 0.31) + std::max(h - middle, 0.0) * 0.65;
        if (score <= best) continue;
        best = score;
        const auto target = glm::mix(eye, summit, 0.88);
        view.pos = {float(eye.x), 95.0f, float(eye.y)};
        view.target = {float(target.x), float((h - land.ground(target)) * 0.45), float(target.y)};
    }
    return view;
}
inline View cropRowsView(View view, const town::Plan& plan) {
    const glm::dvec2 origin(view.pos.x, view.pos.z);
    const auto home = grid::cellAt(origin.x, origin.y);
    double best = 1e9;
    for (int z = -2; z <= 2; ++z)
        for (int x = -2; x <= 2; ++x)
            gen::forEachField(plan, {home.x + x, home.z + z}, [&](const gen::CropField& field) {
                if (field.crop == town::Crop::Ploughed || field.poly.empty()) return;
                glm::dvec2 centre(0.0);
                for (const auto p : field.poly) centre += p / double(field.poly.size());
                const double distance = glm::distance(centre, origin);
                if (distance >= best) return;
                best = distance;
                const auto eye = centre - field.along * 14.0, aim = centre + field.along * 24.0;
                view.pos = {float(eye.x), 1.72f, float(eye.y)};
                view.target = {float(aim.x), 0.75f, float(aim.y)};
            });
    return view;
}
inline View warehouseView(View view, const town::Plan& plan) {
    const glm::dvec2 anchor(view.target.x, view.target.z);
    std::vector<glm::dvec2> sites;
    for (const auto& hood : plan.hoods())
        if (hood.zone == grid::Zone::Industrial) sites.push_back(hood.centre);
    std::stable_sort(sites.begin(), sites.end(), [anchor](const auto a, const auto b) {
        return glm::distance(a, anchor) < glm::distance(b, anchor);
    });
    if (sites.size() > 4) sites.resize(4);
    double best = 1e9;
    for (const auto site : sites) {
        const auto sample = grid::cellAt(site.x, site.y);
        for (int z = -2; z <= 2; ++z)
            for (int x = -2; x <= 2; ++x) {
                const grid::CellCoord cell{sample.x + x, sample.z + z};
                for (const auto& building : gen::planCell(plan, cell)) {
                    if (building.type != gen::BuildingType::Warehouse) continue;
                    const glm::dvec2 at = grid::cellOrigin(cell) + glm::dvec2(building.centre);
                    const glm::dvec2 front(building.forward), side(front.y, -front.x);
                    const glm::dvec2 lo(building.footprint.min), hi(building.footprint.max);
                    bool crosses = false;
                    for (double width : {lo.x, hi.x})
                        for (double depth : {lo.y, hi.y}) {
                            const auto corner = at + side * width + front * depth;
                            crosses = crosses || grid::cellAt(corner.x, corner.y) != cell;
                        }
                    const double score = glm::distance(at, anchor) + (crosses ? 0.0 : 4000.0);
                    if (score >= best) continue;
                    best = score;
                    const auto eye = at + front * 96.0 + side * 58.0;
                    view.pos = {float(eye.x), 58.0f, float(eye.y)};
                    view.target = {float(at.x), 6.0f, float(at.y)};
                }
            }
    }
    return view;
}
inline View mountainView(View view, const terrain::Island& land) {
    const auto& mountain = land.massif();
    if (!mountain.placed) return ridgeCountryView(view, land);
    const std::string_view name = view.name;
    const glm::dvec2 side(-mountain.axis.y, mountain.axis.x);
    glm::dvec2 eye = mountain.valley;
    float clearance = 3.0f;
    if (name == "mountain-face") {
        eye = mountain.summit + mountain.axis * 2400.0 + side * 2450.0;
        clearance = 430.0f;
    } else if (name == "mountain-approach") {
        eye = mountain.summit + mountain.axis * 18000.0 + side * 4200.0;
        clearance = 2850.0f;
    }
    const auto target = glm::mix(mountain.summit, mountain.valley, 0.12);
    view.pos = {float(eye.x), clearance, float(eye.y)};
    view.target = {float(target.x), 0.0f, float(target.y)};
    return view;
}
inline View riverView(View view, const town::Plan& plan) {
    const auto& land = plan.island();
    if (std::string_view(view.name)=="river-village") {
        int best=0;
        for (const auto& site:plan.riverSites()) {
            const auto goal=site.meadow();
            const auto channel=land.watershed().sample(site.bank);
            if (!channel) continue;
            const auto eye=site.bank+site.front*std::min(19.,channel->halfWidth);
            const auto water=land.watershed().sample(eye);
            if (!water || water->depth<=0.) continue;
            const auto around=grid::cellAt(goal.x,goal.y);
            int count=0;
            for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x)
                for (const auto& house:gen::planCell(plan,{around.x+x,around.z+z})) count+=house.riverside;
            if (count<=best) continue;
            best=count;
            view.pos={eye.x,water->surface+8.-land.ground(eye),eye.y};
            view.target={goal.x,3.8,goal.y};
            if (count>=12) break;
        }
        if (best) return view;
    }
    if (std::string_view(view.name) == "river-crossing") {
        for (const auto& bridge : plan.roads().viaducts) {
            if (!bridge.river || bridge.pylons.empty()) continue;
            const auto& road = plan.roads().roads[bridge.road];
            double arc = 0.0;
            const double centre = (bridge.a0 + bridge.a1) * 0.5;
            for (std::size_t i = 1; i < road.pts.size(); ++i) {
                const auto a = road.pts[i - 1], b = road.pts[i];
                const double length = glm::distance(a, b);
                if (arc + length < centre || length <= 0.0) {
                    arc += length;
                    continue;
                }
                const auto course = (b - a) / length;
                const auto at = a + course * (centre - arc);
                const auto eye = at - course * 127.0 + glm::dvec2(-course.y, course.x) * 215.0;
                view.pos = {float(eye.x), 76.0f, float(eye.y)};
                view.target = {float(at.x), 4.0f, float(at.y)};
                return view;
            }
        }
    }
    const auto& water = land.watershed();
    const auto reaches = water.reaches();
    if (reaches.empty() || reaches.front().kind != terrain::Watercourse::River) return ridgeCountryView(view, land);
    const auto mouth = std::find_if(reaches.begin(), reaches.end(), [](const auto& reach) { return reach.to.surface == 0.0; });
    const auto river = reaches.first(mouth == reaches.end() ? reaches.size() : std::size_t(mouth + 1 - reaches.begin()));
    const std::string_view name = view.name;
    std::size_t reach = name == "river-source" ? 0 : name == "river-lowland" ? river.size() * 3 / 4 : river.size() - 1;
    if (name == "river-bank") {
        double best = -1.;
        for (std::size_t i = 0; i < reaches.size(); ++i) {
            const auto& r = reaches[i];
            if (r.from.halfWidth < 25. || r.from.surface < 8.) continue;
            const double cut = land.height(r.from.position) - r.from.surface;
            if (cut > best) { best = cut; reach = i; }
        }
    }
    if (name == "river-confluence") {
        for (std::size_t i = 1; i < reaches.size(); ++i) {
            const auto p = reaches[i].from.position;
            const auto nearby = water.reachesNear(p);
            const auto count = std::count_if(nearby.begin(), nearby.end(), [&](std::size_t j) {
                return reaches[j].kind == terrain::Watercourse::River && reaches[j].to.position == p;
            });
            if (count < 2) continue;
            reach = i;
            break;
        }
    }
    const auto& r = reaches[reach];
    const auto course = glm::normalize(r.to.position - r.from.position);
    const glm::dvec2 across(-course.y, course.x);
    const auto focus = glm::mix(r.from.position, r.to.position, name == "river-confluence" ? 0.0 : 0.6);
    const auto eye = focus - 165.0 * course + 110.0 * across;
    view.pos = {float(eye.x), 96.0f, float(eye.y)};
    view.target = {float(focus.x), 0.0f, float(focus.y)};
    return view;
}
inline View lakeCountryView(View view, const terrain::Island& land, const std::optional<town::Lake>& lake) {
    if (!lake) return ridgeCountryView(view, land);
    const auto centre = (lake->lo + lake->hi) * 0.5;
    const double radius = glm::length(lake->hi - lake->lo) * 0.45;
    double best = -1e9;
    for (int i = 0; i < 16; ++i) {
        const double angle = 0.392699081698724 * i;
        const auto eye = centre + glm::dvec2(std::cos(angle), std::sin(angle)) * (radius + 360.0);
        const double h = land.ground(eye);
        const double nearBank = land.ground(glm::mix(eye, centre, 0.6));
        const double score = -std::abs(h - lake->surface - 62.0) - std::max(nearBank - h, 0.0) * 2.0;
        if (score <= best) continue;
        best = score;
        view.pos = {float(eye.x), 76.0f, float(eye.y)};
        view.target = {float(centre.x), lake->surface - float(land.ground(centre)) + 18.0f, float(centre.y)};
    }
    return view;
}
inline View equipmentView(View view, const weapons::Table& table, const terrain::Island& island) {
    const glm::dvec2 front(std::sin(table.yaw), std::cos(table.yaw));
    const glm::dvec2 centre(table.base.x, table.base.z);
    const glm::dvec2 eye = centre + 3.8 * front + 1.0 * glm::dvec2(front.y, -front.x);
    view.pos = {float(eye.x), float(table.base.y + 2.25 - island.ground(eye)), float(eye.y)};
    view.target = {float(centre.x), float(table.base.y + .87 - island.ground(centre)), float(centre.y)};
    return view;
}
inline void placeView(Camera& cam, const View& v, const terrain::Island& island) {
    const auto lift = [&](glm::vec3 p) { return p+glm::vec3(0.f,float(island.ground({p.x,p.z})),0.f); };
    cam.fovY = glm::radians(v.fov);
    cam.pos = lift(v.pos); cam.lookAt(lift(v.target));
}
}                    

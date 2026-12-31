#include "gen/parcel_geometry.hpp"
#include "gen/interior.hpp"
#include "gen/apartment_plan.hpp"
#include "gen/office_roof.hpp"
#include "gen/police_station.hpp"
#include "gen/windows.hpp"

namespace gen {
namespace {

void addLevels(InteriorPlan& out, Footprint box, const FacadeSpec& f, float& y) {
    for (int i = 0; i < f.floors; ++i) {
        const float h = i == 0 ? f.groundHeight : f.floorHeight;
        out.floors.push_back({box, y, y + h, f, i});
        y += h;
    }
}

void entrance(InteriorPlan& p, Footprint box, const FacadeSpec& f, float y) {
    const Wall w=parcel::walls(box,p.outline,y)[0];
    const float corner = std::min(f.corner, w.width * .25f);
    const Repeat bays = repeatAlong(w.width - 2.0f * corner, f.bay);
    for (int bay=0;bay<bays.count;++bay) {
        const bool main=bay==bays.count/2;
        if (!main && !shopDoor(f.street,bay,bays.count)) continue;
        const float left=corner+bays.step*float(bay);
        const auto& spec=main ? f.doorSpec : windowAt(f,0,bay,bays.count,true);
        const Rect opening=openingIn({{left,0.f},{left+bays.step,f.groundHeight}},spec);
        float width=opening.w(),x=opening.centre().x;
        if (spec.kind==WindowKind::Storefront) {
            const Rect inside=opening.inset(spec.frame);
            const Repeat panes=repeatAlong(inside.w(),1.6f);
            width=panes.step;
            x=inside.min.x+panes.centre(panes.count/2);
        }
        const float height=std::clamp(opening.h(),2.08f,2.4f);
        const auto at=w.frame.at(x,opening.min.y);
        const glm::vec3 aperture{std::max(.46f,width*.5f-.04f),height,std::max(spec.depth+.15f,.34f)};
        if (main) {
            p.door=at;
            p.aperture=aperture;
        } else p.shopDoors.push_back({at,aperture});
    }
}

void tower(InteriorPlan& out, const HighRiseParams& p) {
    float y = 0.0f;
    for (const auto& section : highRiseSections(p)) {
        if (out.floors.empty()) entrance(out,section.box,section.facade,y);
        addLevels(out,section.box,section.facade,y);
    }
}

void industrialPlan(InteriorPlan& p, const BuildingParams& model) {
    p.use = InteriorUse::Industrial;
    const bool flex = model.type == BuildingType::Flex;
    const auto& w = model.warehouse;
    const auto& f = model.flex;
    Footprint office = flex ? f.box : w.annex;
    if (flex) office.min.y = office.max.y - f.officeDepth;
    const Footprint hall = flex ? Footprint{{f.box.min.x + .5f, f.box.min.y}, {f.box.max.x - .5f, office.min.y}} : w.hall;
    if (office.size().x <= 0) {
        const float bay = (hall.size().x - 2) / float(w.docks);
        p.door = {hall.min.x + 1 + bay * .5f, 0, hall.max.y};
        p.aperture = {.63f, 2.22f, .48f};
        p.floors.push_back({hall, 0, w.height, {}, 0});
        p.hall = IndustrialHall{hall, w.height, -1, p.door, false};
        p.stairs = hallStairs(hall);
        p.roofParapet = .7f;
        p.enclosed = p.switchback = true;
        return;
    }
    const auto& facade = flex ? f.office : w.annexFacade;
    float y = 0;
    entrance(p, office, facade, y);
    addLevels(p, office, facade, y);
    const bool right = hall.centre().x > office.centre().x;
    const int face = flex ? 2 : right ? 1 : 3;
    const float crossAisle = 1.92f;
    const glm::vec3 opening = flex ? glm::vec3(p.door.x, 0, office.min.y)
        : glm::vec3(right ? office.max.x : office.min.x, 0, office.max.y - crossAisle);
    p.hall = IndustrialHall{hall, flex ? f.hallHeight : w.height, face, opening, flex};


    p.stairs = annexStairs(office, flex, right, crossAisle);
    p.roofParapet = .8f;
    p.enclosed = p.switchback = true;
}

}

Footprint towerStair(const HighRiseParams& tower, const std::vector<HighRiseSection>& sections, bool& returning) {

    InteriorPlan plan{};
    plan.seed = tower.seed;
    plan.use = InteriorUse::Tower;

    plan.floors.reserve(4);
    for (const auto& section : sections)
        for (int i = 0; i < section.facade.floors && plan.floors.size() < 3; ++i)
            plan.floors.push_back({section.box, 0, section.facade.groundHeight, {}, i});
    plan.floors.push_back({sections.back().box, 0, 0, {}, 0});
    planInteriorCore(plan);
    returning = plan.switchback;
    return plan.stairs.value_or(stairFootprint(sections.back().box, false, tower.seed));
}

int InteriorPlan::floorAt(float y) const {
    for (std::size_t i = floors.size(); i-- > 0;)
        if (y + .045f >= floors[i].base) return int(i);
    return 0;
}

glm::vec3 InteriorPlan::liftAt(int floor) const {
    const auto& inner = shaft.value();
    const float y = floor == 0 ? door.y : floors[std::size_t(floor)].base;
    return {inner.centre().x, y + .05f, inner.max.y + .96f};
}

glm::vec3 InteriorPlan::local(glm::dvec3 at) const {
    const glm::vec3 p(at - origin);
    const glm::vec2 xz(p.x, p.z), right(front.y, -front.x);
    return {glm::dot(xz, right), p.y, glm::dot(xz, front)};
}

glm::dvec3 InteriorPlan::world(glm::vec3 at) const {
    const glm::vec2 xz = glm::vec2(front.y, -front.x) * at.x + front * at.z;
    return origin + glm::dvec3(xz.x, at.y, xz.y);
}

std::optional<InteriorPlan> groundPlan(const Placement& p,glm::dvec2 cellOrigin) {
    if (p.type!=BuildingType::Barn && p.type!=BuildingType::Shed) return interiorPlan(p,cellOrigin);
    const auto model=p.model();
    if (p.type==BuildingType::Shed && model.shed.carport) return std::nullopt;
    const auto centre=cellOrigin+glm::dvec2(p.centre);
    const bool barn=p.type==BuildingType::Barn;
    InteriorPlan out{};
    out.use=barn ? InteriorUse::Barn : InteriorUse::Shed;
    out.origin={centre.x,p.base,centre.y};
    out.front=p.forward;
    out.seed=p.seed;
    const auto box=barn ? model.barn.box : model.shed.box;
    const float top=barn ? model.barn.eave : model.shed.eave;
    FacadeSpec facade;
    facade.floors=1;
    facade.groundHeight=top;
    facade.bay=box.size().y/(barn ? model.barn.sideWindows : 1);
    facade.wall=barn ? model.barn.wall : model.shed.wall;
    out.floors.push_back({box,barn ? .3f : 0.f,top,facade,0});
    return out;
}

std::optional<InteriorPlan> interiorPlan(const Placement& p, glm::dvec2 cellOrigin) {
    if (!hasInterior(p)) return std::nullopt;
    const auto b = p.model();
    const glm::dvec2 centre = cellOrigin + glm::dvec2(p.centre);
    InteriorPlan out{InteriorUse::House, p.seed, {centre.x, p.base, centre.y}, p.forward, {}, {}, {}, {}, {}, 0};
    out.facility = p.facility;
    float floor = 0.0f;
    switch (p.type) {
        case BuildingType::Warehouse:
        case BuildingType::Flex:
            industrialPlan(out, b);
            return out;
        case BuildingType::Civic:
            out.use = InteriorUse::Civic;
            floor = b.civic.plinth;
            entrance(out, b.civic.box, b.civic.facade, floor);
            addLevels(out, b.civic.box, b.civic.facade, floor);
            break;
        case BuildingType::Victorian:
            floor = .5f;
            entrance(out, b.victorian.box, b.victorian.facade, floor);
            addLevels(out, b.victorian.box, b.victorian.facade, floor);
            break;
        case BuildingType::Villa:
            entrance(out, b.villa.box, b.villa.facade, floor);
            addLevels(out, b.villa.box, b.villa.facade, floor);
            break;
        case BuildingType::RowHouse:
            out.partyWalls=b.office.partyWalls;
            out.rowHouse=b.office.rowHouse;
            entrance(out,b.office.box,b.office.facade,floor);
            addLevels(out,b.office.box,b.office.facade,floor);
            break;
        case BuildingType::Loft:
        case BuildingType::Office:
            if (p.facility == Facility::None && accessibleRoof(b.office)) out.roofParapet = b.office.parapet;
            out.waterTank = b.office.waterTank;
            out.partyWalls = b.office.partyWalls;
            out.outline=b.office.outline;
            out.apartments=b.office.apartments || p.cornerShop || p.outline.angular();
            out.residentialBlock=b.office.apartments;
            out.use = b.office.shops ? InteriorUse::Shop :
                      b.office.stone != StoneHouse::None || out.apartments ? InteriorUse::House : InteriorUse::Office;
            entrance(out, b.office.box, b.office.facade, floor);
            addLevels(out, b.office.box, b.office.facade, floor);
            break;
        case BuildingType::HighRise:
            out.use = InteriorUse::Tower;
            tower(out, b.highRise);
            out.crown = b.highRise.crown;
            out.roofParapet = crownParapet(out.crown);
            break;
        default:
            return std::nullopt;
    }
    if (policeFacility(p.facility)) station::core(out);
    else if (out.residentialBlock) {
        const apartments::Core core(out.floors.front().bounds,out.seed);
        out.stairs=core.stairs;
        out.shaft=core.lift;
        out.switchback=out.enclosed=true;
    } else planInteriorCore(out);
    if (!out.stairs) out.roofParapet = 0;
    return out;
}

}

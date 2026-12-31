#include "gen/hedge.hpp"
#include "gen/garden_fence.hpp"
#include "gen/esplanade.hpp"
#include "gen/paseo_hedges.hpp"
#include "gen/embankment.hpp"
#include "gen/yard.hpp"

#include "gen/cell.hpp"
#include "gen/city_ground.hpp"
#include "gen/fence.hpp"
#include "rng.hpp"

#include <array>

namespace gen {
namespace {

using S = FenceStyle;

constexpr std::array<S, 5> kFronts{S::Picket, S::Iron, S::BrickWall, S::Hedge, S::Picket};
constexpr std::array<S, 4> kBacks{S::Board, S::Hedge, S::ChainLink, S::Board};
constexpr std::array<glm::vec3, 5> kPaints{{{0.95f, 0.95f, 0.92f},
                                            {0.95f, 0.95f, 0.92f},
                                            {0.85f, 0.9f, 0.95f},
                                            {0.95f, 0.88f, 0.8f},
                                            {0.7f, 0.82f, 0.72f}}};

glm::vec3 colourOf(S style, Rng& r) {
    switch (style) {
        case S::Picket: return r.pick(kPaints);
        case S::Board: return r.chance(0.6f) ? glm::vec3(0.62f, 0.46f, 0.32f) : glm::vec3(0.58f, 0.56f, 0.52f);
        case S::Iron: return glm::vec3(0.05f);
        case S::ChainLink: return glm::vec3(0.7f, 0.7f, 0.68f);
        case S::BrickWall: return {0.85f, 0.75f, 0.7f};
        default: return glm::vec3(r.uniform(0.85f, 1.15f));
    }
}

FenceSpec spec(S style, bool front, Rng& r) {
    FenceSpec s;
    s.style = style;
    s.color = colourOf(style, r);
    s.height = style == S::Hedge      ? (front ? r.uniform(0.9f, 1.3f) : r.uniform(1.6f, 2.1f))
               : style == S::BrickWall ? r.uniform(0.6f, 0.9f)
               : style == S::ChainLink ? 1.5f
               : front                 ? r.uniform(0.85f, 1.1f)
                                       : r.uniform(1.7f, 1.95f);
    s.missing = r.chance(0.15f) ? 0.12f : 0.01f;                          
    s.lean = r.chance(0.2f) ? 0.15f : 0.02f;
    s.seed = r.next();
    if (style==S::Hedge) hedges::sizeForGarden(s,front);
    return s;
}

}              

void addPlotFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell,
                   const town::Plot& plot, int lod, std::vector<FencePanel>* panels, float gateX, glm::vec2 drive, const fire::Cell* damage) {
    if (lod >= 2) return;
    const glm::dvec2 origin = grid::cellOrigin(cell);
    const GroundFn ground = [&](glm::vec2 xz) {
        return float(plan.island().ground(origin + glm::dvec2(xz)));
    };
                                                                 
    const glm::vec2 c(plot.centre - origin), f(plot.front), r(plot.right());
    const glm::vec2 h = glm::vec2(plot.size * 0.5) + 0.25f;
    const auto at = [&](float x, float y) { return c + r * (x * h.x) + f * (y * h.y); };
    const float gate = (plot.zone == grid::Zone::Industrial ? 4.0f : 1.14f) / h.x;

    const auto frontage = [&](const FenceSpec& s, float centre) {
        const auto span = [&](float a, float b) {
            if (b-a>.35f/h.x) fenceRun(m, {at(a,1), at(b,1)}, s, ground, lod, panels, damage);
        };
        const auto cut = [&](float a, float b) {
            if (drive.y <= 0.f) return span(a,b);
            span(a, std::min(b, (drive.x-drive.y)/h.x));
            span(std::max(a, (drive.x+drive.y)/h.x), b);
        };
        cut(-1,centre-gate);
        cut(centre+gate,1);
    };

    if (plot.zone == grid::Zone::Industrial) {
        Rng rr(rng::hash(plot.seed, 0xFE11));
        FenceSpec s = spec(S::ChainLink, false, rr);
        s.height = 2.1f, s.barbed = true;
        frontage(s,0.f);
        fenceRun(m, {at(-1, 1), at(-1, -1), at(1, -1), at(1, 1)}, s, ground, lod, panels, damage);
        return;
    }
    if (plot.zone != grid::Zone::Residential) return;

    const auto block=glm::ivec2(glm::floor(plot.centre/360.));
    Rng hood(plan.frame().streaming ? rng::hash(plan.seed(),0xFE7C,block.x,block.y)
                                    : rng::hash(plan.seed(),0xFE7C,plot.hood));
    const S frontA = hood.pick(kFronts), frontB = hood.pick(kFronts), back = hood.pick(kBacks);
    Rng rr(rng::hash(plot.seed, 0xFE12));
    if (!plot.tight && !rr.chance(0.08f)) {                                                                      
        const FenceSpec s = spec(rr.chance(0.7f) ? frontA : frontB, true, rr);
        frontage(s,gateX/h.x);
    }
    const FenceSpec s = spec(rr.chance(0.75f) ? back : rr.pick(kBacks), false, rr);
    const float frontYard = 1.0f - 5.0f / h.y;
                                                                            
    std::vector<glm::vec2> run;
    if (!(plot.shared & town::Plot::kSharedLeft)) run.push_back(at(-1, frontYard));
    run.push_back(at(-1, -1));
    run.push_back(at(1, -1));
    if (!(plot.shared & town::Plot::kSharedRight)) run.push_back(at(1, frontYard));
    fenceRun(m, run, s, ground, lod, panels, damage);
}

                                                                           
void addParkHedge(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, const town::Plot& plot,
                  int lod, std::vector<FencePanel>* panels, const fire::Cell* damage) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    const GroundFn ground = [&](glm::vec2 xz) { return float(plan.island().ground(origin + glm::dvec2(xz))); };
    const glm::vec2 c(plot.centre - origin), f(plot.front), r(plot.right());
    const glm::vec2 h = glm::vec2(plot.size * 0.5) - 0.5f;
    const auto at = [&](float x, float y) { return c + r * (x * h.x) + f * (y * h.y); };
    Rng rr(rng::hash(plot.seed, 0xFE13));
    FenceSpec s = spec(S::Hedge, true, rr);
    s.missing = 0.0f;
    const float gx = 1.5f / h.x, gy = 1.5f / h.y;
    for (const float sx : {-1.0f, 1.0f})
        for (const float sy : {-1.0f, 1.0f})
            fenceRun(m, {at(sx * gx, sy), at(sx, sy), at(sx, sy * gy)}, s, ground, lod, panels, damage);
}

// Separate gardens start at the solid party wall. A single gate cut at
// the plot centre would have closed off all but one of the front walks.
static void rowGardens(MeshBuilder& m,const town::Plan& plan,grid::CellCoord cell,
                       const town::Plot& plot,const Placement& b,int lod,
                       std::vector<FencePanel>* panels,const fire::Cell* damage) {
    const auto origin=grid::cellOrigin(cell);
    const GroundFn ground=[&](glm::vec2 at){ return float(plan.island().ground(origin+glm::dvec2(at))); };
    const auto point=[&](float x,float z){ return b.centre+x*b.walk.right()+z*b.forward; };
    const auto lo=b.footprint.min,hi=b.footprint.max;
    const float end=float(plot.size.y*.5)+.22f;
    const auto left=point(lo.x,end),right=point(hi.x,end);
    Rng r(rng::hash(b.seed,0xF017));
    const auto front=spec(b.row.style%2 ? S::Picket : S::Iron,true,r);
    const auto rear=spec(S::Board,false,r);
    const float gate=b.walk.mouth+.42f;
    fenceRun(m,{point(lo.x,hi.y),left,point(b.walk.gate.x-gate,end)},front,ground,lod,panels,damage);
    fenceRun(m,{point(b.walk.gate.x+gate,end),right},front,ground,lod,panels,damage);
    fenceRun(m,{point(lo.x,lo.y),point(lo.x,-end),point(hi.x,-end)},rear,ground,lod,panels,damage);
    if (!(b.partyWalls&2)) {
        fenceRun(m,{right,point(hi.x,hi.y)},front,ground,lod,panels,damage);
        fenceRun(m,{point(hi.x,-end),point(hi.x,lo.y)},rear,ground,lod,panels,damage);
    }
}

void addCellFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod,
                   std::vector<FencePanel>* panels, const fire::Cell* damage, const town::RoadView* nearby) {
    const auto plots = plan.plotsAt(cell);
    // A divided avenue can extend into a cell without any lots. Reuse
    // the existing survey there to avoid querying every vacant cell twice.
    if (plots.plots.empty() && (lod>=2 || nearby)) {
        if (lod<2) avenue::hedges(m,plan,*nearby,cell,lod,panels,damage);
        return;
    }
    const auto roads=plan.roadsNear(cell,88.);
    if (lod<2) avenue::hedges(m,plan,roads,cell,lod,panels,damage);
    if (plots.plots.empty()) return;
    const Banks banks(plan,cell,roads);
    const auto buildings = planCell(plan,cell);
    for (const auto& ref : plots.plots) {
        const auto& plot = *ref.plot;
        if (plot.site!=town::PublicSite::None) {
            if (panels) paseo::panels(plan.island(),plot,grid::cellOrigin(cell),*panels);
            continue;
        }
        bool buried=false;
        for(double a:{-1.,0.,1.}) for(double b:{-1.,0.,1.})
            buried |= banks.covers(plot.centre+plot.right()*(a*.5*plot.size.x)+plot.front*(b*.5*plot.size.y),.6);
        if(buried) continue;
        if (isPark(plot)) {
            addParkHedge(m, plan, cell, plot, lod, panels, damage);
            continue;
        }
        if (plot.square || plot.parking != town::ParkingUse::None) continue;
        const auto b = std::find_if(buildings.begin(), buildings.end(), [&](const Placement& p){return p.plot==ref.index;});
        bool gardenFront=false;
        if (plan.showcase()==town::Showcase::None && lod<2) {
            for (auto unit=b;unit!=buildings.end() && unit->plot==ref.index;++unit) {
                if (const auto court=garden::plan(*unit)) {
                    const auto ground=[&](glm::vec2 p) {
                        return float(plan.island().ground(grid::cellOrigin(cell)+glm::dvec2(p)));
                    };
                    garden::furniture(m,*unit,court,ground,lod,panels,damage);
                    gardenFront=true;
                }
            }
        }
        if (gardenFront || (plot.zone!=grid::Zone::Residential && plot.zone!=grid::Zone::Industrial)) continue;
        if (plan.island().ground(plot.centre) < kMinPadGround) continue;
        if (b != buildings.end() && (b->fuel || b->desert || b->outline.angular() || b->apartments || policeFacility(b->facility))) continue;
        if (b!=buildings.end() && b->type==BuildingType::RowHouse) {
            for (auto unit=b;unit!=buildings.end() && unit->plot==ref.index;++unit)
                rowGardens(m,plan,cell,plot,*unit,lod,panels,damage);
            continue;
        }
        float gateX = 0;
        if (b != buildings.end() && b->walk.width > 0) {
            const auto delta = b->centre + b->walk.at(1.f) - glm::vec2(plot.centre-grid::cellOrigin(cell));
            gateX = glm::dot(delta,glm::vec2(plot.right()));
        }
        glm::vec2 drive(0);
        if (b != buildings.end() && b->drive.width>0 && !b->worksParking())
            drive = {gateX + b->drive.gate.x-b->walk.gate.x,b->drive.mouth+.40f};
        addPlotFences(m, plan, cell, plot, lod, panels, gateX, drive, damage);
    }
}

}                  

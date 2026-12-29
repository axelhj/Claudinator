#include "gen/airfield.hpp"
#include "gen/hub_apron.hpp"
#include "gen/airport_carts.hpp"
#include "gen/sandwich.hpp"

#include "gen/terrain_drape.hpp"
#include "mesh.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

namespace {

constexpr float kRunwayLift = 0.03f, kPaintLift = 0.045f;
constexpr double kJunctionUv = 1000.0;                                                   
const Surface kWhitePaint{Material::TrimPaint, {0.92f, 0.92f, 0.9f}};
const Surface kYellowPaint{Material::TrimPaint, {0.95f, 0.72f, 0.1f}};

const Surface kApron{Material::Concrete, {0.5f, 0.49f, 0.47f}};

Surface runwaySurface(const town::Airfield& airfield) {
    return airfield.military ? Surface{Material::Concrete, {0.62f, 0.62f, 0.6f}}
                             : Surface{Material::Asphalt, {0.55f, 0.55f, 0.55f}};
}

glm::vec2 pavementUv(const town::Airfield& a, double u, double v,town::hub::Rect area,Material m) {
    if (a.widebodyAirport()) return hub_apron::uv(u,v,area,m);
    return a.military || m!=Material::Asphalt ? glm::vec2(float(u), float(v)) : glm::vec2(float(v + kJunctionUv), float(u));
}

void drapedPavement(std::vector<Vertex>& out, const town::Airfield& a, glm::dvec2 origin,
                    const TerrainSurface& terrain, double lift) {
    const double half = a.length * .5, width = a.width * .5;
    const auto pavement = [&](double u0, double u1, double v0, double v1, const Surface& surface, bool) {
        const std::vector<glm::dvec2> footprint{
            a.at(u0, v0) - origin, a.at(u1, v0) - origin, a.at(u1, v1) - origin, a.at(u0, v1) - origin};

        drape::polygon(out, terrain, footprint, lift, [&](glm::dvec2 p, double y, glm::vec3 normal) {
            const auto uv = a.local(p + origin);
            return Vertex{{float(p.x), float(y), float(p.y)}, normal,
                pavementUv(a,uv.x,uv.y,{u0,u1,v0,v1},surface.material),
                surface.tint, std::uint32_t(surface.material), surface.material==Material::Crop ? hub_apron::grassId : kAirfieldPavement};
        });
    };
    pavement(-half, half, -width, width, runwaySurface(a), true);
    pavement(-a.apronHalf(), a.apronHalf(), a.apronFrom(), a.apronTo(), kApron, false);
    if (a.widebodyAirport()) {
        for (auto r : town::hub::runway) pavement(r.u0,r.u1,r.v0,r.v1,runwaySurface(a),true);
        hub_apron::concrete(pavement);
        hub_apron::pitches(pavement);
    }
}

struct Ctx {
    const town::Airfield& a;
    grid::CellCoord cell;
    glm::dvec2 origin;
    std::vector<Vertex>& out;

    bool owns(double u, double v) const {
        const glm::dvec2 p = a.at(u, v);
        return grid::cellAt(p.x, p.y) == cell;
    }
    glm::vec3 local(double u, double v, double y) const {
        const glm::dvec2 p = a.at(u, v) - origin;
        return {float(p.x), float(a.height + y), float(p.y)};
    }
    template <typename UV>
    void flat(double u0, double u1, double v0, double v1, float lift, const Surface& s, UV&& uvAt) const {
        // A centre-owned quad can straddle a cell that independently switched
        // to draped pavement. Clip both paint and tarmac to that same border.
        const auto mid = a.at((u0 + u1) * .5, (v0 + v1) * .5) - origin;
        const auto extent = (glm::abs(a.along) * (u1 - u0) + glm::abs(a.side) * (v1 - v0)) * .5;
        constexpr double size = grid::kCellSize;
        if (mid.x < -extent.x || mid.y < -extent.y || mid.x > size + extent.x || mid.y > size + extent.y) return;
        std::vector<glm::dvec2> poly{a.at(u0, v0) - origin, a.at(u1, v0) - origin,
                                     a.at(u1, v1) - origin, a.at(u0, v1) - origin};
        const glm::dvec2 corners[] = {{0, 0}, {size, 0}, {size, size}, {0, size}};
        for (int i = 0; i < 4 && poly.size() >= 3; ++i)
            poly = drape::clip(poly, corners[i], corners[(i + 1) % 4], 1.);
        if (poly.size() < 3) return;
        const auto vertex = [&](glm::dvec2 p) {
            const auto uv = a.local(p + origin);
            return Vertex{{float(p.x), float(a.height + lift), float(p.y)}, {0, 1, 0},
                          uvAt(uv.x, uv.y), s.tint, std::uint32_t(s.material),
                          s.material==Material::TrimPaint ? 0u : s.material==Material::Crop ? hub_apron::grassId : kAirfieldPavement};
        };
        const Vertex first = vertex(poly[0]);
        for (std::size_t i = 1; i + 1 < poly.size(); ++i) {
            auto b = vertex(poly[i]), c = vertex(poly[i + 1]);
            const float winding = glm::cross(b.pos - first.pos, c.pos - first.pos).y;
            if (std::abs(winding) < 1e-7f) continue;
            if (winding < 0.f) std::swap(b, c);
            out.insert(out.end(), {first, b, c});
        }
    }
    void paint(double u0, double u1, double v0, double v1, const Surface& s = kWhitePaint) const {
        flat(u0, u1, v0, v1, kPaintLift, s, [](double u, double v) { return glm::vec2(float(v), float(u)); });
    }
};

void runwayPaint(const Ctx& c, bool cross) {
    const auto& a=c.a;
    const double half=a.length*.5,w=a.width*.5;
    const bool numbered=cross || a.widebodyAirport();
    for (const double side : {-1.0, 1.0}) {
        const double v=side*(w-1.2);
        if (!numbered) c.paint(-half,half,v-.45,v+.45);
        else {
            const double junction=cross ? 0. : town::hub::crossU;
            c.paint(-half,junction-31.,v-.45,v+.45);
            c.paint(junction+31.,half,v-.45,v+.45);
        }
    }
    const double threshold = std::min(140.0, half * 0.42);
    for (double u = -half + threshold; u + 30.0 <= half - threshold; u += 50.0)
        if (!cross || std::abs(u+15.)>45.) c.paint(u,u+30.,-.45,.45);
    const int bars = numbered ? 8 : a.military ? 6 : 4;
    for (const double e : {-1.0, 1.0}) {
        if (numbered) hub_apron::numbers(c,e);
        const double u0 = e * (half - 6.0), u1 = e * (half - 36.0);
        for (int i = 0; i < bars; ++i)
            for (const double s : {-1.0, 1.0}) {
                const double v = s * (3.0 + (w - 6.0) * (i + 0.5) / bars);
                c.paint(std::min(u0, u1), std::max(u0, u1), v - 0.9, v + 0.9);
            }
        const double am = e * (half - std::min(a.military ? 400.0 : 300.0, half * 0.8));
        const double al = a.military ? 22.0 : 15.0;
        for (const double s : {-1.0, 1.0}) c.paint(am - al, am + al, s * w * 0.32 - w * 0.09, s * w * 0.32 + w * 0.09);
    }
}

void runway(const Ctx& c,int lod) {
    const auto& a=c.a;
    const auto pavement=[&](double u0,double u1,double v0,double v1,const Surface& s,bool strip) {
        c.flat(u0,u1,v0,v1,strip ? kRunwayLift : kApronLift,s,[&](double u,double v) {
            return pavementUv(a,u,v,{u0,u1,v0,v1},s.material);
        });
    };
    pavement(-a.length*.5,a.length*.5,-a.width*.5,a.width*.5,runwaySurface(a),true);
    if (lod<2) runwayPaint(c,false);
    if (!a.widebodyAirport()) return;
    for (auto r : town::hub::runway) pavement(r.u0,r.u1,r.v0,r.v1,runwaySurface(a),true);
    hub_apron::concrete(pavement);
    hub_apron::pitches(pavement);
    if (lod>=2) return;
    auto cross=a;
    cross.centre=a.at(town::hub::crossU,0.);
    cross.along=a.side, cross.side=a.along;
    cross.length=2.*town::hub::halfLength, cross.width=2.*town::hub::halfWidth;
    runwayPaint({cross,c.cell,c.origin,c.out},true);
    hub_apron::taxiPaint(c);
}

void apron(const Ctx& c, const Hangar& h, int lod) {
    const town::Airfield& a = c.a;
    c.flat(-a.apronHalf(), a.apronHalf(), a.apronFrom(), a.apronTo(), kApronLift, kApron,
           [&](double u,double v){return glm::vec2(float(u+(a.widebodyAirport()?4000.:0.)),float(v));});
    if (lod >= 2) return;
    const auto helipad = [&](glm::dvec2 p, double half) {
        const double x = p.x, y = p.y;
        for (double side : {-1., 1.}) {
            c.paint(x + side*half - .16, x + side*half + .16, y - half + .16, y + half - .16, kYellowPaint);
            c.paint(x - half - .16, x + half + .16, y + side*half - .16, y + side*half + .16, kYellowPaint);
            c.paint(x + side*1.72 - .36, x + side*1.72 + .36, y - 2.48, y + 2.48);
        }
        c.paint(x - 1.36, x + 1.36, y - .36, y + .36);
    };
    if (a.military) helipad({kAttackU, a.apronFrom() + kAttackV}, 8.6);
    for (int i = 0; i < heliCount(a); ++i) helipad(a.local(heliStand(a, i)), 13.);
    if (a.widebodyAirport()) {
        const double y=a.apronTo()-6.;
        for (double u:{cart::kBays-cart::kSpacing,cart::kBays,cart::kBays+cart::kSpacing})
            c.paint(u-.045,u+.045,y-1.6,y+1.6,kYellowPaint);
        c.paint(cart::kBays-cart::kSpacing,cart::kBays+cart::kSpacing,y+1.51,y+1.6,kYellowPaint);
        const auto lead = [&](glm::dvec2 p, double half, double nose) {
            const double x = p.x, y = p.y;
            c.paint(x - .22, x + .22, 1., y - nose, kYellowPaint);
            c.paint(x - 2.5, x + 2.5, y - nose, y - nose + .4, kYellowPaint);
            for (double s : {-1., 1.}) {
                const double u = x + s * half;
                c.paint(u - .15, u + .15, y - nose - 2., y + nose + 2.);
                c.paint(std::min(u, u - 3.*s), std::max(u, u - 3.*s), y + nose + 2., y + nose + 2.3);
            }
        };
        for (int i = 0; i < widebodyCount(a); ++i) lead(a.local(widebodyStand(a, i)), 36., 34.);
        for (int i = 1; i < aircraftCount(a); ++i) lead(a.local(aircraftStand(a, i)), 11., 11.);
    }
    c.paint(h.u - 0.3, h.u + 0.3, 1., h.front, kYellowPaint);
}

template<class Part>
void terminal(const town::Airfield& a, int lod, Part emit) {
    constexpr Surface glass{Material::Glass,{.20f,.44f,.56f}}, silver{Material::Aluminum,{.82f,.86f,.91f}};
    constexpr Surface concrete{Material::Concrete,{.58f,.59f,.55f}}, blue{Material::TrimPaint,{.02f,.24f,.56f}};
    const float z = float(a.apronTo()) - 25.f;
    emit(glass,{-18,6,z},{36,6,12},true);
    emit(concrete,{-18,1,z},{36.1f,1,12.1f},false);
    emit(blue,{-18,5.3f,z},{36.25f,.48f,12.25f},false);
    for (int i=0;i<6;++i) {
        const float u = -48.f+12.f*i;
        const float rise = 1.15f-.36f*std::abs(i-2.5f);
        emit(silver,{u,12.f+rise,z},{5.97f,rise,16.5f},true);
        if (lod<2) for (float x : {u-5.8f,u,u+5.8f})
            for (float side : {-1.f,1.f}) emit(silver,{x,6,z+12.15f*side},{.12f,6,.16f},false);
    }
    for (float u : {-42.f,-18.f,6.f}) {
        emit(silver,{u,5,z-21},{1.85f,1.7f,9},true);
        emit(blue,{u,5,z-30},{2.4f,2.1f,2.4f},true);
        emit(concrete,{u,1.7f,z-28},{.7f,1.7f,.7f},true);
    }
}

void buildings(MeshBuilder& m, const town::Airfield& a, const Hangar& h, int lod) {
    const float hu = float(h.u), hf = float(h.front), hb = float(h.back), hw = float(h.half), eave = float(h.eave);
    const float t = 0.3f, dh = float(h.doorHalf), dy = float(h.doorHeight);
    const Surface walls{Material::CorrugatedSteel, a.military ? glm::vec3(0.36f, 0.39f, 0.33f) : glm::vec3(0.55f, 0.13f, 0.09f)};
    const Surface roof{Material::CorrugatedSteel, a.military ? glm::vec3(0.3f, 0.32f, 0.3f) : glm::vec3(0.42f, 0.43f, 0.44f)};
    const float mid = (hf + hb) * 0.5f, depth = (hb - hf) * 0.5f;
    m.surface = walls;
    m.box({hu, eave * 0.5f, hb - t * 0.5f}, {hw, eave * 0.5f, t * 0.5f});
    for (const float s : {-1.0f, 1.0f}) m.box({hu + s * (hw - t * 0.5f), eave * 0.5f, mid}, {t * 0.5f, eave * 0.5f, depth - t});
    const float jamb = (hw - dh) * 0.5f;
    for (const float s : {-1.0f, 1.0f}) m.box({hu + s * (dh + jamb), eave * 0.5f, hf + t * 0.5f}, {jamb, eave * 0.5f, t * 0.5f});
    m.box({hu, (dy + eave) * 0.5f, hf + t * 0.5f}, {dh, (eave - dy) * 0.5f, t * 0.5f});
    m.surface = roof;
    m.gableRoof({hu - hw, hf}, {hu + hw, hb}, eave, float(h.rise), false, 0.6f, &walls);
    if (lod < 2) {                                                                    
        m.surface = kWhitePaint;
        for (const float s : {-1.0f, 1.0f}) m.box({hu + s * (dh + 0.25f), dy * 0.5f, hf - 0.05f}, {0.25f, dy * 0.5f, 0.12f});
        m.box({hu, dy + 0.25f, hf - 0.05f}, {dh + 0.5f, 0.25f, 0.12f});
        for (const float s : {-1.0f, 1.0f})
            for (const float z : {hf, hb}) m.box({hu + s * hw, eave * 0.5f, z}, {0.2f, eave * 0.5f, 0.2f});
    }
}

void tower(MeshBuilder& m,const town::Airfield& a,int lod) {
    const auto at=towerCentre(a);
    const float tu=float(at.x),tv=float(at.y);
    towerShop(a,lod,[&](Surface finish,glm::vec3 centre,glm::vec3 half,bool) {
        m.surface=finish;
        m.box(centre,half);
    });
    m.surface = Surface{Material::Glass, {0.45f, 0.5f, 0.55f}};
    m.box({tu, 10.5f, tv}, {3.4f, 1.5f, 3.4f});
    m.surface = Surface{Material::TrimPaint, {0.9f, 0.9f, 0.88f}};
    m.box({tu, 12.2f, tv}, {3.8f, 0.2f, 3.8f});
}

} // namespace

std::array<glm::dvec2, 2> barracksOf(const town::Airfield& a) {
    return {{{-26.0, a.apronTo() - 10.0}, {-3.0, a.apronTo() - 10.0}}};
}

Hangar hangarOf(const town::Airfield& a) {
    Hangar h;
    h.half = a.military ? 30.0 : 22.0;
    h.u = -town::kApronHalf + 12.0 + h.half;
    h.back = a.apronTo() - 3.0;
    h.front = h.back - (a.military ? 44.0 : 32.0);
    h.eave = a.military ? 14.0 : 11.0, h.rise = a.military ? 5.0 : 6.0;
    h.doorHalf = h.half - 4.0, h.doorHeight = h.eave - 2.5;
    return h;
}

// Assign whole spans to the cell containing their midpoint. The same spans
// produce the wire mesh and the breakable panels, even across a cell seam.
void airfieldFence(MeshBuilder& m,const town::Airfield& a,grid::CellCoord cell,int lod,
                   std::vector<FencePanel>* panels) {
    if (lod>=2 || !(a.military || town::largeAirport(a))) return;
    const auto origin=grid::cellOrigin(cell);
    const double end=a.length*.5+town::kPadEnd-4., front=a.padFront()+4.;
    const double back=a.apronTo()+town::kPadBack-4.;
    const double reach=grid::kCellSize*.71+12.;
    if (!a.covers(origin+grid::kCellSize*.5,reach)) return;
    FenceSpec wire;
    wire.style=FenceStyle::ChainLink;
    wire.height=a.military ? 3.2f : 2.85f;
    wire.barbed=a.military;
    wire.color={.42f,.47f,.49f};
    const auto ground=[&](glm::vec2){return float(a.height);};
    const auto run=[&](glm::dvec2 p,glm::dvec2 q) {
        const int count=int(std::ceil(glm::distance(p,q)/21.5));
        const auto point=[&](int i){return glm::mix(p,q,double(i)/count);};
        int first=-1;
        for (int i=0;i<=count;++i) {
            const auto mid=(point(i)+point(std::min(i+1,count)))*.5;
            if (i<count && grid::cellAt(mid.x,mid.y)==cell) {
                if (first<0) first=i;
            } else if (first>=0) {
                fenceRun(m,{glm::vec2(point(first)-origin),glm::vec2(point(i)-origin)},wire,ground,lod,panels);
                break;
            }
        }
    };
    constexpr double gate=9.;
    if (a.widebodyAirport()) hub_apron::fence(a,end,back,gate,run);
    else {
        run(a.at(-end,back),a.at(town::kGateU-gate,back));
        run(a.at(town::kGateU+gate,back),a.at(end,back));
        run(a.at(-end,front),a.at(end,front));
    }
    for (double u : {-end,end}) run(a.at(u,front),a.at(u,back));
}

void addAirfields(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod, const TerrainSurface* terrain) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    const auto local = plan.showcaseAirfields(origin - 190.0, origin + grid::kCellSize + 190.0);
    const auto& airfields = plan.showcase() == town::Showcase::Airports ? local : plan.airfields();
    for (const town::Airfield& a : airfields) {
        if (!a.covers(origin+grid::kCellSize*.5,grid::kCellSize*.71+12.)) continue;
        MeshBuilder fences(out);
        airfieldFence(fences,a,cell,lod);
        const Ctx c{a, cell, origin, out};
        const Hangar h = hangarOf(a);
        if (lod >= 2 && terrain) {
            drapedPavement(out, a, origin, *terrain, .06);
        } else {
            runway(c, lod);
            apron(c, h, lod);
        }
        const std::size_t first = out.size();
        MeshBuilder m(out);
        if (c.owns(h.u, (h.front + h.back) * 0.5)) buildings(m, a, h, lod);
        if (c.owns(towerCentre(a).x,towerCentre(a).y)) tower(m,a,lod);
        if (a.length >= 3000. && c.owns(-18.,a.apronTo()-25.))
            terminal(a,lod,[&](Surface finish,glm::vec3 at,glm::vec3 half,bool) {
                m.surface=finish;
                m.box(at,half);
            });
        if (a.widebodyAirport()) hub_apron::freight(lod,[&](Surface s,glm::vec3 at,glm::vec3 half,bool) {
            if (c.owns(at.x,at.z)) { m.surface=s; m.box(at,half); }
        });
        const bool mirrored = a.along.x * a.side.y - a.along.y * a.side.x < 0.0;
        for (std::size_t i = first; i < out.size(); ++i) {
            const glm::vec3 q = out[i].pos, n = out[i].normal;
            out[i].pos = c.local(q.x, q.z, q.y + kApronLift);
            const glm::dvec2 nx = a.along * double(n.x) + a.side * double(n.z);
            out[i].normal = {float(nx.x), n.y, float(nx.y)};
        }
        if (mirrored)
            for (std::size_t i = first; i + 2 < out.size(); i += 3) std::swap(out[i + 1], out[i + 2]);
    }
}

void addFarAirfields(std::vector<Vertex>& out, const town::Plan& plan, glm::dvec2 origin, double size,
                     const TerrainSurface& terrain) {
    const auto local = plan.showcaseAirfields(origin - town::kBaseLength * .5, origin + size + town::kBaseLength * .5);
    const auto& airfields = plan.showcase() == town::Showcase::Airports ? local : plan.airfields();
    for (const auto& a : airfields) {
        const double half = a.length * .5;
        const double reach = std::hypot(half, a.apronTo());
        if (glm::distance(a.centre, glm::clamp(a.centre, origin, origin + size)) > reach) continue;
        drapedPavement(out, a, origin, terrain, .12);
    }
}

void airfieldBoxes(std::vector<ColliderBox>& out, const town::Plan& plan, grid::CellCoord cell) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    for (const town::Airfield& a : plan.airfields()) {
        const Hangar h = hangarOf(a);
        const glm::dvec2 mid = a.at(h.u, (h.front + h.back) * 0.5);
        const glm::vec2 forward(a.side);
        const auto add = [&](double u, double v, double y0, double y1, double hu, double hv) {
            const glm::dvec2 p = a.at(u, v) - origin;
            out.push_back({{float(p.x), float(a.height + (y0 + y1) * 0.5), float(p.y)}, {float(hu), float((y1 - y0) * 0.5), float(hv)}, forward});
        };
        if (a.length>=3000.) terminal(a,2,[&](Surface,glm::vec3 at,glm::vec3 half,bool solid) {
            const auto p=a.at(at.x,at.z);
            if (solid && grid::cellAt(p.x,p.y)==cell) add(at.x,at.z,at.y-half.y,at.y+half.y,half.x,half.z);
        });
        if (a.widebodyAirport()) hub_apron::freight(2,[&](Surface,glm::vec3 at,glm::vec3 half,bool solid) {
            const auto p=a.at(at.x,at.z);
            if (solid && grid::cellAt(p.x,p.y)==cell) add(at.x,at.z,at.y-half.y,at.y+half.y,half.x,half.z);
        });
        const auto centre=towerCentre(a);
        const auto shop=a.at(centre.x,centre.y);
        if (grid::cellAt(shop.x,shop.y)==cell) {
            towerShop(a,2,[&](Surface,glm::vec3 at,glm::vec3 half,bool solid) {
                if (solid) add(at.x,at.z,at.y-half.y,at.y+half.y,half.x,half.z);
            });
            add(centre.x,centre.y,9.,12.4,3.4,3.4);
        }
        if (grid::cellAt(mid.x, mid.y) != cell) continue;
        const double t = 0.3, depth = (h.back - h.front) * 0.5, mv = (h.front + h.back) * 0.5;
        add(h.u, h.back - t * 0.5, 0.0, h.eave, h.half, t * 0.5);
        for (const double s : {-1.0, 1.0}) add(h.u + s * (h.half - t * 0.5), mv, 0.0, h.eave, t * 0.5, depth);
        const double jamb = (h.half - h.doorHalf) * 0.5;
        for (const double s : {-1.0, 1.0}) add(h.u + s * (h.doorHalf + jamb), h.front + t * 0.5, 0.0, h.eave, jamb, t * 0.5);
        add(h.u, h.front + t * 0.5, h.doorHeight, h.eave, h.doorHalf, t * 0.5);
        add(h.u, mv, h.eave, h.eave + h.rise * 0.5, h.half, depth);                      
    }
}

}                  

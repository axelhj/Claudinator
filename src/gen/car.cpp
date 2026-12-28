#include "gen/car.hpp"
#include "gen/car_design.hpp"
#include "gen/roadster.hpp"
#include "gen/freight.hpp"
#include "gen/motorcycle.hpp"
#include "mesh.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
namespace gen {
namespace car_detail {
static Shape bodyDimensions(Model m) {
    Shape s{};
    switch (family(m)) {
        case Model::Semi: case Model::FreightTrailer: return freightShape(m);
        case Model::Roadster: return roadsterShape();
        case Model::Saetta:
            s = {4.59f,1.975f,.353f,2.69f,.25f,.646f,.885f,.888f,1.188f,.22f,-.622f,-1.34f,1.246f};
            s.midEngine=true; s.tumble=.156f;
            s.endRound=.536f;
            return s;
        case Model::Hatchback:
            s = {3.94f,1.71f,.305f,2.46f,.26f,.71f,.91f,.86f,1.02f,.23f,-1.23f,-1.77f,1.49f};
            s.endRound = .31f;
            return s;
        case Model::Estate:
            s = {4.96f,1.87f,.34f,2.91f,.30f,.79f,.99f,.94f,1.11f,.27f,-1.87f,-2.27f,1.53f};
            s.tumble = .088f;
            return s;
        case Model::Pickup:
            s = {5.36f,1.99f,.406f,3.22f,.435f,1.03f,1.11f,.98f,1.39f,.64f,-.35f,-.54f,1.91f};
            s.rearGlass = false;
            s.tumble = .08f;
            s.endRound = .26f;
            return s;
        case Model::Executive:
            s = {5.23f,1.94f,.357f,3.16f,.285f,.80f,.99f,.91f,1.27f,.47f,-1.19f,-1.94f,1.49f};
            s.endRound = .29f;
            return s;
        case Model::Coupe:                                   
            s = {4.45f, 1.84f, 0.34f, 2.6f, 0.27f, 0.68f, 0.88f, 0.92f, 0.85f, -0.05f, -0.65f, -1.85f, 1.3f};
            s.tumble = 0.16f, s.endRound = 0.45f;
            return s;
        case Model::Suv:                                
            s = {4.75f, 1.92f, 0.38f, 2.85f, 0.44f, 0.98f, 1.12f, 1.15f, 1.3f, 0.55f, -2.1f, -2.25f, 1.76f};
            s.tumble = 0.1f, s.endRound = 0.36f;
            return s;
        case Model::Van:                                                                       
            s = {5.0f, 1.98f, 0.34f, 3.0f, 0.36f, 0.95f, 1.08f, 1.08f, 1.75f, 1.0f, -2.4f, -2.46f, 1.98f};
            s.tumble = 0.06f, s.endRound = 0.3f, s.rearGlass = false;
            return s;
        case Model::BoxVan:                               
            s = {5.8f, 1.98f, 0.36f, 3.4f, 0.38f, 0.98f, 1.1f, 1.0f, 2.45f, 1.9f, 1.15f, 1.1f, 2.15f};
            s.tumble = 0.06f, s.endRound = 0.3f, s.rearGlass = false;
            s.boxFrom = -2.9f, s.boxTo = 1.0f, s.boxBottom = 0.86f, s.boxTop = 2.9f, s.boxWiden = 0.2f;
            return s;
        default:                
            return {4.8f, 1.82f, 0.33f, 2.8f, 0.3f, 0.74f, 0.95f, 0.98f, 1.0f, 0.2f, -0.95f, -1.55f, 1.45f};
    }
}
static Shape original(Model m) {
    auto s = bodyDimensions(m);
    if (s.openTop || m==Model::Semi || m==Model::FreightTrailer) return s;
    if (m == Model::BoxVan) s.roof=2.01f, s.belt=1.337f, s.nose=1.18f, s.boxWiden=.068f, s.boxTop=2.71f;
    else if (m == Model::Van) s.roof=1.84f, s.belt=1.218f, s.nose=1.06f;
    else if (m == Model::Pickup) s.roof = s.belt + .68f;
    else if (m == Model::Suv) s.roof = s.belt + .61f;
    else if (!isSaetta(m)) s.roof += family(m) == Model::Coupe ? .105f : .065f;
    s.tumble *= .78f;
    return s;
}
Shape shapeOf(Model m) { return coachwork(original(m),m); }
}
namespace {
using namespace car_detail;
using Ring = std::vector<glm::vec2>;                                               
const Surface kCab{Material::TrimPaint, {0.9f, 0.9f, 0.88f}};                                     
constexpr float kPlateW = 0.305f, kPlateH = 0.152f;                                                 
constexpr std::uint32_t kPlateKind = 1;                                      
void plate(MeshBuilder& m, glm::vec3 c, float dir) {
    const glm::vec3 r(dir * kPlateW * 0.5f, 0.0f, 0.0f), u(0.0f, kPlateH * 0.5f, 0.0f), n(0.0f, 0.0f, dir);
    const glm::vec3 p[4] = {c - r - u, c + r - u, c + r + u, c - r + u};
    const glm::vec2 t[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (const int i : {0, 1, 2, 0, 2, 3})
        m.vertices().push_back({p[i], n, t[i], glm::vec3(1.0f), std::uint32_t(Material::Sign), kPlateKind | (0x5A7Eu << 4)});
}
void cap(MeshBuilder& m, const std::vector<glm::vec3>& pts, glm::vec3 out) {
    const glm::vec3 n = glm::cross(pts[1] - pts[0], pts[2] - pts[0]);
    const bool flip = glm::dot(n, out) < 0.0f;
    for (std::size_t i = 1; i + 1 < pts.size(); ++i) {
        const glm::vec3 a = pts[0], b = pts[flip ? i + 1 : i], c = pts[flip ? i : i + 1];
        m.tri(a, b, c, {a.z, a.y}, {b.z, b.y}, {c.z, c.y});
    }
}
Ring circle(glm::vec2 centre, float r, int n) {
    Ring p;
    for (int i = 0; i < n; ++i) {
        const float a = 2.0f * std::numbers::pi_v<float> * (float(i) + 0.5f) / float(n);
        p.push_back(centre + r * glm::vec2(std::cos(a), std::sin(a)));
    }
    return p;
}
constexpr float kWheelInset = 0.13f, kWheelHalfWidth = 0.12f;
void addWheel(MeshBuilder& m, const Shape& s, glm::vec3 c, bool outerPlusX) {
    const float x0 = c.x - kWheelHalfWidth, x1 = c.x + kWheelHalfWidth;
    const Ring tyre = circle({c.z, c.y}, s.wheelR, s.midEngine || s.openTop ? 28 : 16);
    std::vector<glm::vec3> l, r;
    for (const glm::vec2& q : tyre) l.push_back({x0, q.y, q.x}), r.push_back({x1, q.y, q.x});
    m.surface = kRubber;
    cap(m, l, {-1, 0, 0});
    cap(m, r, {1, 0, 0});
    for (std::size_t i = 0; i < tyre.size(); ++i) {
        const std::size_t j = (i + 1) % tyre.size();
        const glm::vec2 mid = (tyre[i] + tyre[j]) * 0.5f - glm::vec2(c.z, c.y);
        cap(m, {l[i], l[j], r[j], r[i]}, {0.0f, mid.y, mid.x});
    }
    const float out = outerPlusX ? x1 + 0.005f : x0 - 0.005f;
    if (s.openTop) return roadsterWheel(m,{out,c.y,c.z},outerPlusX ? 1.f : -1.f);
    std::vector<glm::vec3> hub;
    for (const glm::vec2& q : circle({c.z, c.y}, s.wheelR * (s.midEngine?.803f:.64f), s.midEngine?24:12)) hub.push_back({out, q.y, q.x});
    m.surface = kMetal;
    const float sign = outerPlusX ? 1.f : -1.f;
    const glm::vec3 normal(sign,0,0);
    cap(m, hub, normal);
    const int spokes = s.midEngine ? 10 : s.tumble < .07f ? 8 : 5;
    for (int i=0; i<spokes; ++i) {
        const auto at = [&](float offset,float radius) {
            const float a = (i+offset)*2.f*std::numbers::pi_v<float>/spokes;
            return glm::vec3(out+sign*.003f,c.y+s.wheelR*radius*std::cos(a),c.z+s.wheelR*radius*std::sin(a));
        };
        m.surface={Material::TrimPaint,{.049f,.059f,.075f}};
        if (s.midEngine) {
            cap(m,{at(-.29f,.19f),at(-.245f,.74f),at(.57f,.74f),at(.28f,.19f)},normal);
            continue;
        }
        cap(m,{at(-.18f,.18f),at(-.32f,.56f),at(.32f,.56f),at(.18f,.18f)},normal);
        m.surface=kMetal;
        cap(m,{at(.40f,.12f),at(.45f,.59f),at(.55f,.59f),at(.60f,.12f)},normal);
    }
}
void addBox(MeshBuilder& m, const Shape& s, int lod) {
    const float bw = (s.width + s.boxWiden) * 0.5f;
    const float zc = (s.boxFrom + s.boxTo) * 0.5f, zh = (s.boxTo - s.boxFrom) * 0.5f;
    const float yc = (s.boxBottom + s.boxTop) * 0.5f, yh = (s.boxTop - s.boxBottom) * 0.5f;
    m.surface = kPaint;
    m.box({0.0f, yc, zc}, {bw, yh, zh});
    if (lod > 0) return;
    m.surface = kCab;
    m.box({0.0f, s.boxBottom + yh * 0.7f, zc}, {bw + 0.006f, 0.11f, zh - 0.12f}, kRight | kLeft);
    m.surface = kMetal;
    constexpr float t = 0.03f;
    for (const float x : {bw, -bw})
        for (const float z : {s.boxFrom, s.boxTo}) m.box({x, yc, z}, {t, yh + t, t});
    for (const float y : {s.boxBottom, s.boxTop}) {
        for (const float x : {bw, -bw}) m.box({x, y, zc}, {t, t, zh});
        for (const float z : {s.boxFrom, s.boxTo}) m.box({0.0f, y, z}, {bw, t, t});
    }
}
std::vector<Vertex> build(Model model, int lod, bool wheels, bool interior, const DoorSplit* doors = nullptr, bool detailed = false, int study = 1);
}              
CarSpec carSpec(Model m, glm::vec3 paint) {
    if (isBike(m)) return bike::spec(m,paint);
    const Shape s = shapeOf(m);
    const auto spec = [&](float mass, float torque, float rpm, float drag, bool broad = false) {
        return CarSpec{s.length,s.width,s.wheelR,s.wheelbase,s.width*.5f-kWheelInset,kWheelHalfWidth,
                       mass,carHalfExtents(m),torque,rpm,drag,.012f,broad,m};
    };
    switch (family(m)) {
        case Model::Semi: return spec(7300,2940,5100,3.98f,true);
        case Model::FreightTrailer: return spec(6600,1,5100,1.f);
        case Model::Roadster: return spec(985,242,6800,.69f);
        case Model::Saetta: return m==Model::SaettaSport ? spec(1340,525,8000,.68f) : spec(1435,525,8000,.635f);
        case Model::Hatchback: return spec(1090,195,6900,.61f);
        case Model::Estate: return spec(1630,352,6200,.78f,true);
        case Model::Pickup: return spec(2310,498,5100,1.22f,true);
        case Model::Executive: return spec(1880,473,6700,.67f,true);
        case Model::Coupe: return spec(1300,1.12f*.75f*1300,7000,.58f);
        case Model::Suv: return spec(1950,1.12f*300,6500,1.f);
        case Model::Van: return spec(1950,1.12f*276,5500,1.25f);
        case Model::BoxVan: return spec(2200,1.12f*270,5000,1.85f);
        default: return spec(1450,1.12f*308,6500,.72f,true);
    }
}
std::array<std::vector<glm::vec3>, 3> carCollisionHull(Model model, float bottom) {
    if (isBike(model)) return bike::hull(model, bottom);
    // Sedan and taxi share the original crash rails. Raising the window
    // trim must not move the shoulder contact that governs kerb rollovers.
    const Shape s = model == Model::Sedan || model == Model::Taxi ? original(model) : shapeOf(model);
    std::array<std::vector<glm::vec3>, 3> parts;
    const auto rectangle = [](auto& part, float halfWidth, float y, float z) {
        part.push_back({halfWidth, y, z});
        part.push_back({-halfWidth, y, z});
    };
    const float end = s.length * 0.5f - 0.03f;
    if (model==Model::FreightTrailer) {
        for (auto z:{-end,end}) for (auto y:{1.34f,3.97f}) rectangle(parts[0],1.24f,y,z);
        for (auto z:{-end,3.8f}) for (auto y:{.68f,1.34f}) rectangle(parts[1],1.08f,y,z);
        return parts;
    }
    if (s.tractor) {
        for (auto z:{-end,end}) for (auto y:{bottom,1.08f}) rectangle(parts[0],1.16f,y,z);
        for (auto z:{.35f,end}) for (auto y:{1.08f,1.68f}) rectangle(parts[1],1.19f,y,z);
        for (auto z:{.51f,2.52f}) for (auto y:{1.68f,3.38f}) rectangle(parts[2],1.11f,y,z);
        return parts;
    }
    for (const float z : {-end, s.blBase, 0.0f, s.wsBase, end}) {
        const auto section = sectionAt(s, z);
        rectangle(parts[0], section.halfWidth - 0.04f, bottom, z);
        rectangle(parts[0], section.halfWidth - 0.065f, section.top-.025f, z);
    }
    for (const float z : {s.blBase + 0.06f, s.roofRear, s.roofFront, s.wsBase - 0.06f}) {
        if (s.openTop && z<s.roofFront) continue;
        const auto section = sectionAt(s, z);
        rectangle(parts[1], section.halfWidth - 0.18f, section.top - 0.06f, z);
        rectangle(parts[1], section.halfWidth - s.tumble - 0.15f, section.roof - 0.035f, z);
    }
    if (s.box())
        for (const float z : {s.boxFrom, s.boxTo})
            for (const float y : {s.boxBottom, s.boxTop})
                rectangle(parts[2], (s.width + s.boxWiden) * 0.5f - 0.02f, y, z);
    return parts;
}
std::vector<Vertex> carMesh(Model model, int lod) { return isBike(model) ? bike::mesh(model, true, lod == kBikeDetailLod) : build(model, lod, true, lod == 0); }
std::vector<Vertex> car_detail::preview(Model model, int option) {
    return build(model,0,true,true,nullptr,false,option);
}
CarParts carParts(Model model, bool interior, bool detailed) {
    CarParts p;
    if (isBike(model)) { p.body = bike::mesh(model, false, detailed); return p; }
    const DoorSplit split{{&p.doors[0], &p.doors[1]}};
    p.body = build(model, 0, false, interior, &split, detailed);
    if (interior && model!=Model::FreightTrailer) {
        MeshBuilder m(p.steering);
        addSteeringWheel(m, detailed);
    }
    return p;
}
glm::vec3 carEye(Model model) {
    if (isBike(model)) return bike::eye(model);
    const Shape s = shapeOf(model);
    const Cabin c = cabinOf(s);
    const float z = c.frontBack + .19f - .35f * (c.recline - .23f);
    const float ceiling = sectionAt(s, z).roof - .18f;
    const float sight = std::max({c.seatTop + .8f, c.wheel.y + kSteeringRim + .09f, s.belt + .215f});
    return {c.seatX - .055f, std::min(sight, ceiling), z};
}
CarCabin carCabin(Model model) {
    if (isBike(model)) return {bike::saddle(model), {.43f,0,.3f}, -.4f, 1.1f};
    const Shape s = shapeOf(model);
    const Cabin c = cabinOf(s);
    const DoorSpan d = doorSpan(s);
    const bool van = model == Model::Van || model == Model::BoxVan;
    const float z = c.frontBack + (van ? .26f : .245f);
    // The head is above and behind the hip, clear of the sloping windscreen.
    const float behind = van ? .16f : .39f;
    const float roof = std::min(sectionAt(s, z - behind).roof, sectionAt(s, z + .08f).roof);
    return {{c.seatX, c.seatTop, z}, {sectionAt(s, d.to).halfWidth, 0.f, d.to}, d.from, roof - c.seatTop - .065f, c.floor};
}
glm::mat4 carSteeringFrame(Model model, float steer) {
    const glm::mat4 f = glm::rotate(glm::translate(glm::mat4(1.0f), cabinOf(shapeOf(model)).wheel), kWheelTilt, glm::vec3(1, 0, 0));
    return glm::rotate(f, steer * kWheelLock, glm::vec3(0, 0, 1));
}
glm::mat4 carDoorFrame(Model model, int side, float open) {
    glm::vec3 h = carCabin(model).hinge;
    if (side != 0) h.x = -h.x;
    const float a = (side == 0 ? -1.0f : 1.0f) * kDoorOpen * std::clamp(open, 0.0f, 1.0f);
    return glm::translate(glm::mat4(1.0f), h) * glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 1, 0)) *
           glm::translate(glm::mat4(1.0f), -h);
}
std::vector<Vertex> carWheel(Model model) {
    if (isBike(model)) return bike::wheel(model);
    std::vector<Vertex> v;
    MeshBuilder m(v);
    addWheel(m, shapeOf(model), {0.0f, 0.0f, 0.0f}, true);
    return v;
}
static float heightOf(Model m, const Shape& s) {
    if (m==Model::Semi) return 3.60f;
    float top = std::max(s.roof, s.boxTop);
    if (m == Model::Estate || m == Model::Suv) top += .055f;
    if (m == Model::Taxi) top = s.roof + 0.21f;             
    return top;
}
float carInertiaHeight(Model m) { return isBike(m) ? 1.4f : heightOf(m, bodyDimensions(m)); }
glm::vec3 carHalfExtents(Model m) {
    if (isBike(m)) return bike::spec(m).half;
    const Shape s = shapeOf(m);
    const float top = heightOf(m, s);
    return {(s.width + (s.box() ? s.boxWiden : 0.0f)) * 0.5f, top * 0.5f, s.length * 0.5f};
}
namespace {
std::vector<Vertex> build(Model model, int lod, bool wheels, bool interior, const DoorSplit* doors, bool detailed, int study) {
    std::vector<Vertex> v;
    MeshBuilder m(v);
    const Shape s = study ? coachwork(original(model),model,study==2) : original(model);
    if (model==Model::SaettaSport) trackTrim(m,lod);
    model = family(model);
    const bool styled = study && metallic(model);
    const float hw = s.width * 0.5f, half = s.length * 0.5f;
    if (model==Model::FreightTrailer) {
        freightBox(m,lod);
        if (wheels) for (float x:{hw-kWheelInset,-hw+kWheelInset}) for (float z:{-4.92f,-3.58f})
            addWheel(m,s,{x,s.wheelR,z},x>0.f);
        return v;
    }
    if (model==Model::Semi) tractorTrim(m,lod);
    const Surface paint = s.box() ? kCab : kPaint;
    const Lining lining{cabinOf(s).liningFrom, s.wsBase + 0.05f, {Material::Cloth, {0.11f, 0.11f, 0.115f}},
                        {Material::Cloth, {0.45f, 0.43f, 0.4f}}};
    loftBody(m, s, lod, paint, interior ? kClearGlass : kGlass, interior ? &lining : nullptr, doors);
    if (interior) addInterior(m, s, model, !doors, detailed);
    if (s.box()) addBox(m, s, lod);
    if (model == Model::Pickup) {
        const float rear = -half+.16f, front = s.blBase-.025f;
        const float z = (front+rear)*.5f, depth = (front-rear)*.5f;
        m.surface = kRubber;
        m.box({0,1.102f,z},{hw-.12f,.023f,depth});
        m.surface = paint;
        for (float side : {-1.f,1.f})
            m.box({side*(hw-.088f),1.195f,z},{.07f,.22f,depth});
        m.box({0,1.17f,rear},{hw-.09f,.245f,.07f});
        m.box({0,1.24f,front},{hw-.09f,.165f,.04f});
        m.surface = kRubber;
        m.box({0,1.29f,rear-.077f},{.16f,.035f,.015f});
        if (!lod) for (int i = -4; i <= 4; ++i)
            m.box({.16f*i,1.127f,z},{.022f,.012f,depth-.08f});
    }
    if (model == Model::Estate || model == Model::Suv) {
        m.surface = kMetal;
        for (float x : {hw-.43f,.43f-hw}) {
            for (float z : {s.roofFront-.21f,s.roofRear+.21f})
                m.box({x,s.roof-.014f,z},{.03f,.061f,.09f});
            m.box({x,s.roof+.035f,(s.roofFront+s.roofRear)*.5f},{.025f,.02f,(s.roofFront-s.roofRear)*.47f});
        }
    }
    if (model == Model::Taxi) {                                             
        const float z = (s.roofFront + s.roofRear) * 0.5f;
        m.surface = kRubber;
        m.box({0.0f, s.roof + 0.02f, z}, {0.3f, 0.03f, 0.1f});
        m.surface = Surface{Material::TrimPaint, {0.95f, 0.93f, 0.85f}};
        m.box({0.0f, s.roof + 0.13f, z}, {0.34f, 0.08f, 0.08f});
    }
    if (s.openTop) roadsterTrim(m,s,lod,doors,interior);
    else if (styled) coachFascia(m,s,model,lod,doors);
    else fascia(m,s,model,paint,lod);
    if (lod > 0) {
        m.surface = kRubber;
        for (const float z : {s.wheelbase * 0.5f, -s.wheelbase * 0.5f})
            m.box({0.0f, s.wheelR, z}, {hw - 0.05f, s.wheelR, s.wheelR * 0.85f});
        if (styled) finishPaint(v,model,s);
        return v;
    }
    const auto door = doorSpan(s);
    const bool chrome = s.openTop || model == Model::Executive || model == Model::Estate;
    for (int side = 0; side < 2; ++side) {
        const float sign = side ? -1.f : 1.f;
        MeshBuilder panel(doors ? *doors->out[side] : v);
        panel.surface = chrome ? kMetal : kRubber;
        const float at = door.from+.19f;
        panel.box({sign*(sectionAt(s,at).halfWidth+.009f),s.belt-.132f,at},{.022f,.023f,.098f});
        const float extent = s.wheelbase*.5f-s.wheelR-.13f;
        for (const auto& range : {DoorSpan{-extent,door.from},door,DoorSpan{door.to,extent}}) {
            const float lo = std::max(-extent,range.from), hi = std::min(extent,range.to);
            if (s.midEngine || hi-lo < .04f) continue;
            auto& target = range.from == door.from ? panel : m;
            target.surface = chrome ? kMetal : kRubber;
            const auto trim = [&](float z) { return glm::vec3(sign*(sectionAt(s,z).halfWidth-.012f),s.sill+.17f,z); };
            target.beam(trim(lo),trim(hi),{sign*.032f,0,0},{0,chrome ? .028f : .052f,0});
        }
        m.surface = model == Model::Pickup || model == Model::Suv ? kRubber : chrome ? kMetal : paint;
        for (float axle : {s.wheelbase*.5f,-s.wheelbase*.5f}) {
            const auto arch = [&](int k,float offset) {
                const float a = float(k)*std::numbers::pi_v<float>/10.f, r = s.wheelR+.078f+offset;
                return glm::vec3(sign*(hw+.039f),s.wheelR+r*std::sin(a),axle+sign*r*std::cos(a));
            };
            for (int k = 0; k < 10; ++k) {
                const float lip = model == Model::Pickup ? .066f : .038f;
                const auto a = arch(k,0), b = arch(k+1,0), c = arch(k+1,lip), d = arch(k,lip);
                m.quad(a,b,c,d,{0,0},{.13f,0},{.13f,lip},{0,lip});
                const glm::vec3 inset(sign*.072f,0,0);
                m.quad(d,c,c-inset,d-inset,{0,0},{.13f,0},{.13f,.07f},{0,.07f});
            }
        }
    }
    if (wheels)
        for (const float z : {s.wheelbase * 0.5f, -s.wheelbase * 0.5f})
            for (const float x : {hw - kWheelInset, -hw + kWheelInset}) addWheel(m, s, {x, s.wheelR, z}, x > 0.0f);
    const float bumperTop = s.sill + 0.26f;
    plate(m, {0.0f, s.sill + 0.15f, half + 0.054f}, 1.0f);
    plate(m, {0.0f, std::max(s.tail - 0.32f, bumperTop + 0.09f), -half - 0.054f}, -1.0f);
    if (styled) {
        finishPaint(v,model,s);
        if (doors) for (auto* panel : doors->out) finishPaint(*panel,model,s);
    }
    return v;
}
}              
}                  

#include "gen/news.hpp"

#include "gen/front_walk.hpp"
#include "gen/station_roof.hpp"
#include "gen/hillside.hpp"

namespace gen {

Placement newsroom(const town::Plan& plan, const town::Station& s, grid::CellCoord cell) {
    const auto& plot = plan.plots()[std::size_t(s.plot)];
    const auto origin = grid::cellOrigin(cell);
    Placement p;
    p.facility = Facility::Newsroom;
    p.plot = s.plot;
    p.seed = plot.seed;
    p.centre = glm::vec2(s.centre-origin);
    p.forward = s.front;
    p.base = float(s.base);
    p.footing = p.base - 2.2f;
    const glm::vec2 half(s.halfW,s.halfD), lot(plot.size*.5);
    p.footprint = {-half,half};
    p.lot = {-lot,lot};
    fitEntrance(plan.island(),origin,p,lot.y);
    planWalk(p,plot,origin);
    return p;
}

constexpr float kParapet = .9f, kWall = .3f;

namespace {

// Backlit letters, built from planar strokes so the sign remains legible
// even when the facade is too small to draw the window reveals.
void newsMarquee(MeshBuilder& m,float hd) {
    m.box({0.f,3.54f,hd+1.69f},{2.f,.435f,.071f});
    m.surface = {Material::Lamp,{.99f,.94f,.87f}};
    const auto line = [&](float x,float y,float a,float b) {
        const glm::vec2 along = glm::normalize(glm::vec2(a-x,b-y));
        const glm::vec3 u = glm::vec3(along,0)*.05f;
        const glm::vec3 dx = glm::vec3(-along.y,along.x,0)*.05f;
        const glm::vec3 mid((x+a)*.5f,3.54f+(y+b)*.5f,hd+1.771f);
        m.quad(mid,glm::vec3(a-x,b-y,0)*.5f+u,dx);
    };
    constexpr float h=.25f;
    line(-1.48f,-h,-1.48f,h);
    line(-1.48f,h,-1.03f,-h);
    line(-1.03f,-h,-1.03f,h);
    line(-.7f,-h,-.7f,h);
    for (float y : {-h,0.f,h}) line(-.7f,y,-.31f,y);
    line(.01f,h,.17f,-h);
    line(.17f,-h,.34f,.09f);
    line(.34f,.09f,.51f,-h);
    line(.51f,-h,.67f,h);
    for (float y : {-h,0.f,h}) line(.99f,y,1.43f,y);
    line(.99f,0,.99f,h);
    line(1.43f,-h,1.43f,0);
}

void barracksTrim(MeshBuilder& m,const OfficeParams& p,float h,int lod) {
    const auto hw = p.box.max.x, hd = p.box.max.y;
    const Surface trim{Material::Aluminum,{.18f,.21f,.19f}};
    constexpr glm::vec3 colours[]{{.35f,.39f,.34f},{.258f,.293f,.262f},{.43f,.393f,.311f}};
    m.surface = {Material::StandingSeam,colours[p.seed%3]};
    if (lod < 2) m.roofTrim = trim;
    m.gableRoof(p.box.min,p.box.max,h,1.65f,true,.27f,&p.facade.wall);
    m.roofTrim.reset();
    m.surface = trim;
    m.box({0.f,2.77f,hd+.69f},{1.45f,.076f,.71f});
    if (lod >= 2) return;
    for (float sign : {-1.f,1.f}) {
        m.beam({sign*1.21f,2.f,hd},{sign*1.21f,2.69f,hd+1.18f},{.068f,0.f,0.f},{0.f,.077f,0.f});
        const float side = sign*(hw+.021f);
        m.box({side,h+.61f,0},{.03f,.32f,.463f});
        if (!lod) for (int i=0;i<5;++i) {
            m.surface = {Material::Aluminum,{.37f,.4f,.35f}};
            m.box({side+sign*.046f,h+.38f+i*.108f,0},{.043f,.022f,.441f});
        }
        m.surface=trim;
        for (float end : {-1.f,1.f}) m.box({sign*(hw-.21f),h*.5f,end*(hd+.063f)},{.062f,h*.5f,.064f});
    }
    m.surface = {Material::Concrete,{.58f,.54f,.45f}};
    m.trimBand(p.box.min,p.box.max,3.14f,3.23f,.037f);
    facility::barracks(m,p,h,lod);
}

} // namespace

void drawFacility(MeshBuilder& m, const OfficeParams& p, int lod) {
    const auto hw = p.box.max.x, hd = p.box.max.y, h = facadeHeight(p.facade);
    facadeAround(m,p.box,p.facade,p.front,lod);
    if (p.facility == Facility::Barracks) {
        barracksTrim(m,p,h,lod);
        return;
    }
    m.surface = {Material::TrimPaint,{.71f,.083f,.057f}};
    m.box({0.f,3.15f,hd+.88f},{2.f,.11f,.88f});
    m.trimBand(p.box.min,p.box.max,h-.33f,h,.12f);
    if (lod<2) {
        newsMarquee(m,hd);
        facility::news(m,p,h,lod);
    }
    m.surface = {Material::Concrete,{.58f,.58f,.56f}};
    m.quad({0,h,0},{0,0,hd},{hw,0,0});
    m.surface = Surface{Material::TrimPaint, {0.92f, 0.92f, 0.9f}};
    const float t = kWall, py = h + kParapet * 0.5f;                                        
    for (const float z : {-1.0f, 1.0f}) m.box({0.0f, py, z * (hd - t * 0.5f + 0.05f)}, {hw + 0.05f, kParapet * 0.5f, t * 0.5f + 0.05f});
    for (const float x : {-1.0f, 1.0f}) m.box({x * (hw - t * 0.5f + 0.05f), py, 0.0f}, {t * 0.5f + 0.05f, kParapet * 0.5f, hd - t});
                                                           
    facility::helipad(m,h,lod);
    facility::stairHouse(m,{hw-2.f,h,-hd+2.f},lod);
    facility::aerial(m,{-hw+1.2f,h,-hd+1.2f},lod);
}

std::vector<ColliderBox> stationBoxes(const Placement& s) {
    std::vector<ColliderBox> out;
    const auto add = [&](glm::vec3 c, glm::vec3 h) {
        const auto p = s.centre + s.forward*c.z + glm::vec2(s.forward.y,-s.forward.x)*c.x;
        out.push_back({{p.x,s.base+c.y,p.y}, h, s.forward});
    };
    const float hw = s.footprint.max.x, hd = s.footprint.max.y, h = float(town::Station::kHeight), t = kWall;
    const float bottom = s.footing - s.base;
    add({0.f,(h+bottom)*.5f,0.f},{hw,(h-bottom)*.5f,hd});
    add({0.0f, h + kParapet * 0.5f, hd - t * 0.5f}, {hw, kParapet * 0.5f, t * 0.5f});
    add({0.0f, h + kParapet * 0.5f, -hd + t * 0.5f}, {hw, kParapet * 0.5f, t * 0.5f});
    for (const float x : {-1.0f, 1.0f}) add({x * (hw - t * 0.5f), h + kParapet * 0.5f, 0.0f}, {t * 0.5f, kParapet * 0.5f, hd});
    add({hw - 2.0f, h + 1.4f, -hd + 2.0f}, {1.3f, 1.4f, 1.3f});
    add({-hw + 1.2f, h + 7.0f, -hd + 1.2f}, {0.15f, 7.0f, 0.15f});
    return out;
}

}                  

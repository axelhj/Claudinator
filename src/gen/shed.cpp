                                                                                          
                                                                           
#include "gen/building.hpp"

#include <array>

namespace gen {
namespace {

constexpr std::array<glm::vec3, 5> kWalls{{{0.62f, 0.2f, 0.16f},
                                           {0.9f, 0.88f, 0.82f},
                                           {0.55f, 0.6f, 0.5f},
                                           {0.6f, 0.5f, 0.38f},
                                           {0.72f, 0.78f, 0.85f}}};

constexpr Surface trim{Material::TrimPaint,{.93f,.92f,.88f}};
constexpr Surface iron{Material::Aluminum,{.145f,.171f,.186f}};

void doorDetails(MeshBuilder& m,const Wall& w,float x0,float width,float top,bool garage) {
    const auto& f=w.frame;
    const float x1=x0+width;
    m.surface=trim;
    m.block(f,{{x0-.072f,top},{x1+.072f,top+.085f}},0,.117f,kNoBack);
    for (float x:{x0-.072f,x1})
        m.block(f,{{x,0},{x+.072f,top}},0,.089f,kFront|kLeft|kRight);
    if (garage) {
        // Four sectional leaves with pressed panels and a rubber bottom seal.
        const float span=(width-.06f)/4, step=(top-.072f)/4;
        m.surface={Material::TrimPaint,{.747f,.738f,.702f}};
        m.face(f,{{x0,0},{x1,top}},.047f);
        for (int j=0;j<4;++j) {
            const float y=.072f+j*step;
            for (int i=0;i<4;++i) {
                const float x=x0+.03f+span*i;
                m.surface=trim;
                m.block(f,{{x+.025f,y+.023f},{x+span-.025f,y+step-.023f}},.043f,.072f,kFront|kTop);
                m.surface={Material::TrimPaint,{.84f,.825f,.781f}};
                m.face(f,{{x+.088f,y+.078f},{x+span-.088f,y+step-.085f}},.079f);
            }
        }
        m.surface=iron;
        m.block(f,{{x0,0},{x1,.071f}},.039f,.077f,kFront|kTop);
        const float x=.5f*w.width;
        m.block(f,{{x-.123f,.777f},{x+.123f,.813f}},.074f,.134f,kNoBack);
        return;
    }
    // Z-braced timber with two strap hinges and a sliding bolt.
    m.surface={Material::TrimPaint,{.71f,.62f,.491f}};
    m.beam(f.at(x0+.027f,.393f,.04f),f.at(x1-.108f,top-.359f,.04f),
           f.right*.081f,f.out*.029f);
    for (float h:{.293f,top-.376f}) {
        m.surface=trim;
        m.block(f,{{x0+.025f,h},{x1-.025f,h+.106f}},.034f,.077f,kNoBack);
        m.surface=iron;
        m.block(f,{{x0-.049f,h+.026f},{x0+.226f,h+.079f}},.068f,.104f,kNoBack);
    }
    m.surface=iron;
    m.block(f,{{x1-.157f,.889f},{x1+.056f,.946f}},.039f,.106f,kNoBack);
    m.block(f,{{x1-.124f,.832f},{x1-.091f,.919f}},.098f,.14f,kNoBack);
}

void gableVent(MeshBuilder& m,const Wall& w,float eave,float rise,float depth) {
    if (rise<.442f) return;
    const float y=eave+std::min(.64f,.413f*rise), x=.5f*w.width;
    const float h=std::min(.174f,.207f*rise), r=std::min(.382f,.146f*w.width);
    m.surface=trim;
    m.block(w.frame,{{x-r-.039f,y-h-.032f},{x+r+.039f,y+h+.032f}},depth,depth+.066f,kNoBack);
    m.surface=iron;
    m.face(w.frame,{{x-r,y-h},{x+r,y+h}},depth+.074f);
    m.surface=trim;
    for (int j=-1;j<=1;++j)
        m.face(w.frame,{{x-r,y+(.52f*j-.073f)*h},{x+r,y+(.52f*j+.074f)*h}},depth+.09f);
}

}              

ShedParams randomShed(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    ShedParams p;
    p.seed = seed;
    p.front = front;
    p.garage = r.chance(0.3f);
    const float width = p.garage ? r.uniform(3.4f, 6.2f) : r.uniform(2.0f, 3.6f);
    const float depth = p.garage ? r.uniform(5.6f, 6.6f) : r.uniform(2.0f, 3.2f);
    p.eave = p.garage ? r.uniform(2.5f, 2.9f) : r.uniform(2.0f, 2.3f);
    p.rise = r.uniform(0.5f, 1.3f);
                                                                                
    const bool alongX = front == 0 || front == 2;
    const glm::vec2 size = alongX ? glm::vec2(width, depth) : glm::vec2(depth, width);
    const glm::vec2 room = glm::max(lot.size() - size - 2.0f, glm::vec2(0.0f));
    glm::vec2 min = lot.min + 1.0f;
    const float along = r.chance(0.5f) ? 0.0f : 1.0f, back = r.uniform(0.0f, 0.25f);
    if (alongX) min += glm::vec2(along * room.x, (front == 0 ? back : 1.0f - back) * room.y);
    else min += glm::vec2((front == 1 ? back : 1.0f - back) * room.x, along * room.y);
    p.box = {min, min + size};
    p.wall = {Material::Clapboard, r.pick(kWalls)};
    p.roof = r.chance(0.6f) ? Surface{Material::Shingles, glm::vec3(r.uniform(0.6f, 1.0f))}
                            : Surface{Material::StandingSeam, {0.55f, 0.57f, 0.6f}};
    p.carport = p.garage && Rng(rng::hash(seed, 0xCA6)).chance(0.5f);                   
    return p;
}

std::vector<LocalBox> carportBoxes(const ShedParams& p) {
    std::vector<LocalBox> out;
    const float h = p.eave;
    for (const glm::vec2 c : {p.box.min + 0.15f, glm::vec2(p.box.max.x - 0.15f, p.box.min.y + 0.15f), p.box.max - 0.15f,
                              glm::vec2(p.box.min.x + 0.15f, p.box.max.y - 0.15f)})
        out.push_back({{c.x - 0.13f, 0.0f, c.y - 0.13f}, {c.x + 0.13f, h, c.y + 0.13f}});                              
    out.push_back({{p.box.min.x - 0.2f, h, p.box.min.y - 0.2f}, {p.box.max.x + 0.2f, h + 0.25f, p.box.max.y + 0.2f}});
    return out;
}

void generateShed(MeshBuilder& m, const ShedParams& p, int lod) {
    const glm::vec2 c = p.box.centre(), h = p.box.size() * 0.5f;
    const bool ridgeX = p.front == 1 || p.front == 3;
    if (p.carport) {
        m.surface = {Material::TrimPaint, p.wall.tint};
        const auto boxes = carportBoxes(p);
        for (std::size_t i = 0; i + 1 < boxes.size(); ++i) {
            const auto& b = boxes[i];
            const glm::vec3 post = (b.min + b.max) * 0.5f;
            m.box(post, (b.max - b.min) * 0.5f, kNoBottom);
            if (!lod) {
                m.surface=iron;
                m.box({post.x,.115f,post.z},{.153f,.115f,.153f},kNoBottom);
                m.surface={Material::TrimPaint,p.wall.tint};
            }
            const glm::vec3 axis = ridgeX ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
            const float sign = glm::dot(post - glm::vec3(c.x, 0, c.y), axis) < 0.0f ? 1.0f : -1.0f;
            const glm::vec3 joint(post.x, p.eave - 0.48f, post.z);
            m.beam(joint, joint + axis * (sign * 0.54f) + glm::vec3(0, .48f, 0),
                   {0.06f, 0, 0.06f}, {0, 0.09f, 0});
        }
        const auto& roof = boxes.back();
        m.box((roof.min + roof.max) * 0.5f, (roof.max - roof.min) * 0.5f, kAllFaces & ~kTop);
        m.surface = {Material::StandingSeam, p.roof.tint * 0.76f};
        const glm::vec2 along = ridgeX ? glm::vec2(0.20f, 0) : glm::vec2(0, 0.20f);
        m.gableRoof(p.box.min - along, p.box.max + along, roof.max.y, .52f * p.rise,
                    ridgeX, .20f, &p.wall);
        if (!lod) {
            const auto walls=footprintWalls(p.box.min,p.box.max,0);
            for (int i:{p.front,(p.front+2)%4}) {
                gableVent(m,walls[i],roof.max.y,.52f*p.rise,.20f);
                m.surface=iron;
                m.face(walls[i].frame,{{-.193f,p.eave+.047f},{walls[i].width+.193f,p.eave+.139f}},.208f);
            }
        }
        return;
    }
    m.surface = p.wall;
    const int sideIndex=(p.front+1)%4;
    const Wall side=footprintWalls(p.box.min,p.box.max,0)[sideIndex];
    const Rect pane{{side.width*.5f-.27f,1.18f},{side.width*.5f+.27f,1.62f}};
    constexpr unsigned face[]={kFront,kRight,kBack,kLeft};
    m.box({c.x, p.eave * 0.5f, c.y}, {h.x, p.eave * 0.5f, h.y}, lod ? kNoBottom : kNoBottom & ~face[sideIndex]);
    if (!lod) m.insetFrame(side.frame,{{0,0},{side.width,p.eave}},pane,.055f);
    m.surface = p.roof;
    if (lod == 0) m.roofTrim = Surface{Material::TrimPaint, {0.93f, 0.92f, 0.88f}};
    m.gableRoof(p.box.min, p.box.max, p.eave, p.rise * (ridgeX ? h.y : h.x), ridgeX, 0.2f, &p.wall);
    m.roofTrim.reset();
    if (lod == 2) return;
    const Wall w = footprintWalls(p.box.min, p.box.max, 0.0f)[std::size_t(p.front)];
    const float dw = p.garage ? std::min(w.width - 0.6f, 2.8f) : 0.9f;
    const float x0 = (w.width - dw) * 0.5f, top = p.garage ? 2.1f : 1.9f;
    m.surface = p.garage ? Surface{Material::TrimPaint, {0.9f, 0.9f, 0.88f}}
                         : Surface{Material::TrimPaint, p.wall.tint * 0.6f};
    m.block(w.frame, {{x0, 0.0f}, {x0 + dw, top}}, 0.0f, 0.04f);
    if (lod == 1) return;
    doorDetails(m,w,x0,dw,top,p.garage);
    gableVent(m,w,p.eave,p.rise*(ridgeX ? h.y : h.x),0);
                                                       
    m.surface = {Material::TrimPaint, {0.93f, 0.92f, 0.88f}};
    for (const Wall& s : footprintWalls(p.box.min, p.box.max, 0.0f)) {
        m.block(s.frame, {{0.0f, 0.0f}, {0.1f, p.eave}}, 0.0f, 0.03f);
        m.block(s.frame, {{s.width-.1f, 0.0f}, {s.width, p.eave}}, 0.0f, 0.03f,kFront|kLeft);
    }
    for (auto r:{Rect{pane.min-glm::vec2(.08f,.08f),{pane.max.x+.08f,pane.min.y}},
                 Rect{{pane.min.x-.08f,pane.max.y},pane.max+.08f}})
        m.block(side.frame,r,0.f,.03f);
    for (auto x:{pane.min.x-.08f,pane.max.x})
        m.block(side.frame,{{x,pane.min.y},{x+.08f,pane.max.y}},0.f,.03f);
    m.surface = {Material::Glass};
    m.windowId=windowId(p.seed,Glass::Home);
    m.face(side.frame,pane,-.025f);
    m.windowId=0;
}

}                  

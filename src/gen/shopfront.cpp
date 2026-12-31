#include "gen/shopfront.hpp"
#include "gen/awning.hpp"

#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {
namespace {

constexpr std::array<glm::vec3, 6> kBoards{{{.044f,.19f,.135f}, {.32f,.048f,.047f}, {.055f,.095f,.18f},
                                            {.037f,.043f,.051f}, {.36f,.20f,.086f}, {.12f,.205f,.23f}}};
constexpr float kFascia = .8f, kSignHeight = .6f;
constexpr Surface kBrass{Material::Aluminum,{.69f,.475f,.215f}};
constexpr Surface kIron{Material::Aluminum,{.087f,.087f,.084f}};

void tradeSymbol(MeshBuilder& m, const Frame& f, unsigned name) {
    m.surface = {Material::Lamp, {.97f,.835f,.58f}};
    const auto bar = [&](float l, float b, float r, float t) { m.face(f, {{l,b},{r,t}}); };
    if (name == 4) { // Pharmacy
        bar(-.065f,-.175f,.065f,.175f);
        bar(-.175f,-.065f,-.065f,.065f);
        bar(.065f,-.065f,.175f,.065f);
    } else if (name == 2) {
        for (const float s : {-1.f,1.f}) {
            const auto c = f.at(s*.10f,.005f);
            m.quad(c, f.right*.088f + f.up*(s*.035f), f.up*.12f);
        }
    } else if (name == 9) {
        m.tri(f.at(0,-.17f),f.at(.15f,.09f),f.at(-.15f,.09f),{.15f,0},{.3f,.26f},{0,.26f});
        bar(-.175f,.112f,.175f,.16f);
        m.surface = {Material::TrimPaint,{.61f,.049f,.035f}};
        m.face(f, {{-.075f,.013f},{-.025f,.061f}}, .005f);
        m.face(f, {{.025f,-.026f},{.069f,.022f}}, .005f);
    } else if (name == 12) {
        bar(-.081f,-.17f,.081f,.072f);
        bar(-.035f,.072f,.035f,.174f);
        m.surface = {Material::TrimPaint,{.235f,.115f,.047f}};
        m.face(f, {{-.082f,-.097f},{.082f,-.012f}}, .005f);
    } else if (name == 15) { // Bank
        m.tri(f.at(-.197f,.079f),f.at(.197f,.079f),f.at(0,.179f),{0,0},{.394f,0},{.197f,.10f});
        bar(-.19f,-.163f,.19f,-.133f);
        for (const float x : {-.124f,0.f,.124f}) bar(x-.022f,-.121f,x+.022f,.052f);
    } else if (name == 1) { // A baker's ear of wheat
        bar(-.011f,-.172f,.011f,.114f);
        for (int i=0; i<3; ++i) for (float side : {-1.f,1.f})
            m.quad(f.at(side*.056f,-.074f+.068f*i), f.right*.043f + side*f.up*.031f, f.up*.024f);
        bar(-.022f,.108f,.022f,.173f);
    } else if (name == 5) { // Barber pole
        bar(-.084f,-.123f,.084f,.123f);
        bar(-.112f,-.174f,.112f,-.137f);
        bar(-.112f,.137f,.112f,.174f);
        for (int i=-1; i<=1; ++i) {
            m.surface = {Material::TrimPaint,i ? glm::vec3(.76f,.043f,.044f) : glm::vec3(.044f,.122f,.55f)};
            m.quad(f.at(0,.065f*i,.007f), f.right*.084f + f.up*.036f, f.up*.021f);
        }
    } else if (name == 14) {
        bar(-.186f,-.091f,.186f,-.056f);
        bar(-.186f,-.038f,.186f,-.008f);
        bar(.063f,-.008f,.186f,.108f);
        m.tri(f.at(-.151f,-.008f),f.at(.063f,-.008f),f.at(.063f,.108f),{0,0},{.21f,0},{.21f,.116f});
    } else { // Café, diner
        bar(-.167f,-.136f,.15f,-.11f);
        bar(-.128f,-.089f,.093f,.043f);
        bar(.093f,-.053f,.161f,-.03f);
        bar(.093f,.01f,.161f,.033f);
        bar(.14f,-.03f,.161f,.01f);
        for (float x : {-.065f,.005f})
            m.quad(f.at(x,.12f), f.right*.012f, f.up*.047f + f.right*.017f);
    }
}

void blade(MeshBuilder& m, const Frame& f, float x, float top, const Shop& store) {
    const unsigned name = store.name, type = name % kShopNames;
    if (!(type == 2 || type == 4 || type == 9 || type == 12 || type == 14 || type == 15 ||
          name == 0 || name == 1 || name == 3 || name == 5 || name == 16 || name == 19 || name == 23))
        return;
    const unsigned emblem = name == 16 ? 1 : name == 23 || name == 19 ? 12 : type;
    const float y = top - .418f;
    m.surface = kIron;
    m.block(f, {{x-.031f,top-.084f},{x+.031f,top-.031f}}, .11f, .94f);
    for (float depth : {.417f, .774f})
        m.block(f, {{x-.014f,y+.267f},{x+.014f,top-.084f}}, depth, depth+.026f, kAllFaces);
    m.surface = kBrass;
    m.block(f, {{x-.045f,y-.267f},{x+.045f,y+.267f}}, .305f, .905f, kAllFaces);
    for (float sign : {-1.f, 1.f}) {
        Frame face{f.at(x+sign*.051f,y,.605f), -sign*f.out, f.up, sign*f.right};
        m.surface = {Material::TrimPaint, type == 4 ? glm::vec3(.033f,.23f,.084f) : store.board*.73f};
        m.face(face, {{-.278f,-.245f},{.278f,.245f}});
        face.origin += face.out*.006f;
        tradeSymbol(m, face, emblem);
    }
}

void shopJoinery(MeshBuilder& m, const Frame& f, float left, float right, float height,
                 glm::vec3 paint, int index, int count, bool door, int lod) {
    // The opening is inset 30 cm from each side of its bay. Keep the centre
    // door bay and all breakable glazing clear, including the sill.
    m.surface = {Material::TrimPaint, paint};
    const auto pier = [&](float x, float half) {
        const float h = height - .16f;
        if (lod) {
            m.face(f, {{x-half,.018f},{x+half,height}}, .09f);
            return;
        }
        m.block(f, {{x-half,.36f},{x+half,h}}, 0,.083f,kFront|kLeft|kRight);
        m.block(f, {{x-half-.023f,.018f},{x+half+.023f,.36f}}, 0,.115f,kFront|kLeft|kRight|kTop);
        m.block(f, {{x-half-.023f,h},{x+half+.023f,height}}, 0,.114f,kFront|kLeft|kRight|kBottom);
    };
    if (!index) pier(left+.153f,.089f);
    if (index+1 == count) pier(right-.153f,.089f);
    else pier(right,.173f);
    if (lod || door) return;
    const float a = left+.289f, b = right-.289f;
    m.block(f, {{a,.021f},{b,.377f}}, -.07f,.065f,kFront|kLeft|kRight|kTop);
    m.surface.tint *= .68f;
    m.face(f, {{a+.085f,.078f},{b-.085f,.321f}}, .072f);
    m.surface.tint *= 1.21f;
    m.face(f, {{a+.103f,.098f},{b-.103f,.301f}}, .078f);
    m.surface = kBrass;
    m.block(f, {{a-.024f,.377f},{b+.024f,.414f}}, -.07f,.12f,kFront|kLeft|kRight|kTop);
}

}

Shop nextShop(Rng& random, int total, int remaining, bool spanish) {
    const int bays = std::min(remaining, total <= 3 ? total : random.chance(.5f) ? 2 : 3);
    auto board = random.pick(kBoards);
    const auto cloth = random.pick(awning::cloth);
    const auto name = random.below(kShopNames) + (spanish ? kShopNames : 0);
    if (name%kShopNames == 4) board = kBoards[0];
    if (name == 5) board = kBoards[2];
    return {bays, board, cloth, name};
}

void shopfront(MeshBuilder& m, const Wall& w, const FacadeSpec& f, std::uint64_t seed, int lod) {
    if (lod >= 2 || w.width < 4.0f) return;
    const float corner = std::min(f.corner, w.width * .25f);
    const Repeat bays = repeatAlong(w.width - 2.0f * corner, f.bay);
    const float top = f.groundHeight - 0.15f, fasciaLo = top - kFascia;
    auto r = shopRng(seed);
    int bay = 0;
    while (bay < bays.count) {
        const auto store = nextShop(r, bays.count, bays.count - bay, f.frenchBalconies);
        const auto& [n, board, canvas, name] = store;
        const float x0 = corner + float(bay) * bays.step, x1 = x0 + float(n) * bays.step;
        const auto& frame = w.frame;
        m.surface = {Material::TrimPaint, board * .8f};
        m.block(frame, {{x0+.025f, fasciaLo}, {x1-.025f, top}}, 0.f, .12f);
        if (!lod) {
            m.surface = kBrass;
            m.block(frame, {{x0+.018f,top-.041f},{x1-.018f,top+.011f}}, .107f,.176f);
            m.block(frame, {{x0+.018f,fasciaLo},{x1-.018f,fasciaLo+.031f}}, .107f,.162f);
            blade(m, frame, x0+.143f, top, store);
        }
        const float sw = std::min((x1 - x0) * 0.8f, 6.0f), sx = (x0 + x1 - sw) * 0.5f, sy = fasciaLo + (kFascia - kSignHeight) * 0.5f;
        const glm::vec3 q[4] = {frame.at(sx, sy, .128f), frame.at(sx+sw, sy, .128f), frame.at(sx+sw, sy+kSignHeight, .128f),
                                frame.at(sx, sy+kSignHeight, .128f)};
        const auto dm = std::uint32_t(std::lround(sw * 10.0f));
        const float tw = float(dm) * .1f;
        const glm::vec2 t[4] = {{0.0f, 0.0f}, {tw, 0.0f}, {tw, kSignHeight}, {0.0f, kSignHeight}};
        const std::uint32_t id = 4u | dm << 4 | name << 12;
        for (const int i : {0, 1, 2, 0, 2, 3})
            m.vertices().push_back({q[i], frame.out, t[i], board, std::uint32_t(Material::Sign), id});

        for (int k = 0; k < n; ++k) {
            const float a = x0 + k * bays.step, b = a + bays.step;
            if (f.groundOwn && f.ground.kind == WindowKind::Storefront && bays.step > 1.1f)
                shopJoinery(m, frame, a, b, fasciaLo, board, k, n, f.door && (bay+k == bays.count/2), lod);
        }
        // Keep placement independent of the shop sequence shared with the glazing.
        Rng shade(rng::hash(seed,bay,0xA721));
        if (shade.chance(.45f)) {
            const float centre = (x0+x1)*.5f;
            const float half = (centre-x0-.24f)*shade.uniform(.55f,1.f);
            awning::wall(m,frame,centre-half,centre+half,fasciaLo,shade.uniform(.83f,1.42f),canvas,lod);
        }
        bay += n;
    }
}

}

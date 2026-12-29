#include "gen/boat.hpp"
#include "gen/boat_crew.hpp"

#include "mesh.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {
namespace {

void panel(MeshBuilder& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 outward) {
    if (glm::dot(glm::cross(b - a, c - a), outward) < 0.0f) std::swap(b, d);
    m.quad(a, b, c, d, {0, 0}, {1, 0}, {1, 1}, {0, 1});
}

void hull(MeshBuilder& mesh, BoatSize size, glm::vec3 tone, bool cargo, bool open, int lod) {
                                                             
    const std::array<glm::vec3, 5> sections{{
        {-0.50f, cargo ? 0.82f : 0.69f, 0.22f}, {-0.32f, 0.98f, 0.0f},
        {0.14f, 1.0f, 0.0f}, {0.38f, 0.73f, 0.25f}, {0.50f, 0.037f, 0.85f}}};
    const auto profile = [&](float arc) {
        const int i = std::min(int(arc), 3);
        const float t = arc - i;
        const auto a = sections[std::max(0, i - 1)], b = sections[i], c = sections[i + 1], d = sections[std::min(i + 2, 4)];
        return 0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * (t * t) +
                       (3.0f * b - a - 3.0f * c + d) * (t * t * t));
    };
    const auto point = [&](float arc, float up, float side) {
        const auto p = profile(arc);
        const float lift = std::clamp(p.z, 0.0f, 1.0f);
        const float y = up < 0.5f ? -size.draft * (1.0f - lift) * (1.0f - 2.0f * up)
                                  : size.deck * (1.0f + 0.25f * lift) * (2.0f * up - 1.0f);
        const float keel = cargo ? 0.73f : 0.23f;
        const float breadth = glm::mix(keel, 1.0f, 1.0f - std::pow(1.0f - up, cargo ? 1.85f : 2.7f));
        const float x = side * size.beam * 0.5f * std::clamp(p.y, 0.037f, 1.0f) * breadth;
        return glm::vec3(x, y, p.x * size.length);
    };
    constexpr std::array<int, 3> rings{7, 4, 2}, levels{5, 3, 2};                                                        
    const int n = 4 * rings[std::size_t(lod)], m = 2 * levels[std::size_t(lod)];
    const auto vertex = [&](float arc, float up, float side, Surface surface) {
        constexpr float e = 0.002f;
        const glm::vec3 along = point(std::min(4.0f, arc + e), up, side) - point(std::max(0.0f, arc - e), up, side);
        const glm::vec3 rise = point(arc, std::min(1.0f, up + e), side) - point(arc, std::max(0.0f, up - e), side);
        const auto p = point(arc, up, side);
        return Vertex{p, side * glm::normalize(glm::cross(rise, along)), {p.z, p.y},
                      surface.tint, std::uint32_t(surface.material), 0};
    };
    auto& out = mesh.vertices();
    for (int i = 0; i < n; ++i) {
        const float a = 4.0f * i / n, b = 4.0f * (i + 1) / n;
        for (const float side : {-1.0f, 1.0f})
            for (int j = 0; j < m; ++j) {
                const float y = float(j) / m, z = float(j + 1) / m;
                const Surface surface = j < m / 2 ? Surface{Material::TrimPaint, {0.26f, 0.042f, 0.026f}}
                    : Surface{cargo ? Material::TrimPaint : Material::CarPaint, tone};
                const auto p = vertex(a, y, side, surface), q = vertex(a, z, side, surface);
                const auto r = vertex(b, z, side, surface), s = vertex(b, y, side, surface);
                if (side > 0) out.insert(out.end(), {p, q, r, p, r, s});
                else out.insert(out.end(), {p, r, q, p, s, r});
            }
        mesh.surface = {Material::StandingSeam, cargo ? glm::vec3(0.27f, 0.29f, 0.29f) : glm::vec3(0.78f, 0.7f, 0.54f)};
        const auto floor = [&](float arc, float side) {
            glm::vec3 p = point(arc, 1.0f, side);
            p.x *= 0.74f;
            p.y = size.deck < .6f ? .18f : .52f;
            return p;
        };
        if (open && a >= 1.0f && b <= 3.0f) {
            for (float side : {-1.0f, 1.0f}) {
                const auto p = point(a, 1, side), q = point(b, 1, side);
                auto r = p, s = q;
                r.x *= 0.74f, s.x *= 0.74f;
                panel(mesh, p, q, s, r, {0, 1, 0});
                panel(mesh, r, s, floor(b, side), floor(a, side), {-side, 0, 0});
            }
            for (const float end : {a, b}) {
                if (end != 1.0f && end != 3.0f) continue;
                auto p = point(end, 1, -1), q = point(end, 1, 1);
                p.x *= 0.74f, q.x *= 0.74f;
                panel(mesh, p, q, floor(end, 1), floor(end, -1), {0, 0, 2.0f - end});
            }
            mesh.surface = {Material::FloorBoards, {0.72f, 0.58f, 0.39f}};
            const auto p = floor(a, -1), q = floor(b, -1), r = floor(b, 1), s = floor(a, 1);
            mesh.quad(p, q, r, s, {p.x, p.z}, {q.x, q.z}, {r.x, r.z}, {s.x, s.z});
        } else {
            panel(mesh, point(a, 1, -1), point(a, 1, 1), point(b, 1, 1), point(b, 1, -1), {0, 1, 0});
        }
        mesh.surface = {Material::TrimPaint, glm::vec3(0.26f, 0.042f, 0.026f)};
        panel(mesh, point(a, 0, -1), point(a, 0, 1), point(b, 0, 1), point(b, 0, -1), {0, -1, 0});
    }
    for (float end : {0.0f, 4.0f})
        for (int j = 0; j < m; ++j) {
            const float a = float(j) / m, b = float(j + 1) / m;
            mesh.surface = {Material::TrimPaint, j < m / 2 ? glm::vec3(0.26f, 0.042f, 0.026f) : tone};
            panel(mesh, point(end, a, -1), point(end, a, 1), point(end, b, 1), point(end, b, -1), {0, 0, end - 2.0f});
        }
}

void cabin(MeshBuilder& m, glm::vec3 a, glm::vec3 half) {
    m.surface = {Material::TrimPaint, {0.80f, 0.87f, 0.87f}};
    m.box(a, half);
    m.surface = {Material::Glass, {0.22f, 0.31f, 0.37f}};
    m.box(a + glm::vec3(0, half.y * 0.36f, 0), {half.x + 0.025f, half.y * 0.23f, half.z + 0.025f}, kLeft | kRight | kFront | kBack);
    m.surface = {Material::TrimPaint, {0.78f, 0.82f, 0.81f}};
    m.box(a + glm::vec3(0, half.y, 0), {half.x + 0.10f, 0.06f, half.z + 0.1f});
}

}              

BoatSize boatSize(BoatKind kind) {
    switch (kind) {
        case BoatKind::Rowboat: return {4.1f, 1.5f, .27f, .42f};
        case BoatKind::Fishing: return {7.4f, 2.8f, .54f, .82f};
        case BoatKind::Transport: return {11.6f, 3.45f, .64f, .98f};
        case BoatKind::Freighter: return {158.0f, 24.0f, 7.0f, 5.2f};
        case BoatKind::Motor: return {6.6f, 2.45f, 0.56f, 0.78f};
        case BoatKind::Sail: return {8.8f, 2.6f, 1.35f, 0.87f};
    }
    return {};
}

void addBoat(MeshBuilder& m, BoatKind kind, std::uint64_t seed, int lod, bool detailed, bool crew) {
    constexpr std::array<glm::vec3, 5> colours{{{0.25f, 0.42f, 0.49f}, {0.52f, 0.19f, 0.10f},
        {0.21f, 0.31f, 0.19f}, {0.32f, 0.45f, 0.55f}, {0.64f, 0.33f, 0.12f}}};
    Rng r(seed);
    const auto size = boatSize(kind);
    const bool cargo = kind == BoatKind::Freighter;
    const auto paint = colours[r.below(colours.size())];
    hull(m, size, kind >= BoatKind::Fishing ? paint :
         cargo ? paint * 0.68f : glm::mix(paint, glm::vec3(0.92f), 0.57f),
         cargo || kind == BoatKind::Transport, kind == BoatKind::Motor || kind == BoatKind::Rowboat, lod);
    if (kind >= BoatKind::Fishing) {
        const auto seat = helm(kind);
        constexpr Surface wood{Material::FloorBoards,{.59f,.31f,.13f}};
        constexpr Surface metal{Material::TrimPaint,{.25f,.31f,.31f}};
        constexpr Surface orange{Material::TrimPaint,{.97f,.28f,.05f}};
        const bool rowing = kind == BoatKind::Rowboat;
        const auto hands = crew ? boatCrew(m.vertices(),seat,rowing,seed) : Grips{};
        m.surface = wood;
        if (rowing) {
            for (float z : {-.34f,.78f}) m.box({0,.42f,z},{.63f,.03f,.14f});
            for (int i=0;i<2;++i) {
                const float side=i==0?-1.f:1.f;
                const auto grip = crew ? hands[i] : glm::vec3(side*.1f,.68f,-.15f);
                const glm::vec3 lock(side*.67f,.51f,grip.z+.08f);
                const auto shaft = glm::normalize(lock-grip);
                const auto tip = lock+shaft*(.48f/std::max(.29f,-shaft.y));
                m.surface = metal;
                m.box(lock-glm::vec3(0,.044f,0),{.04f,.07f,.04f});
                rod(m.vertices(),grip-shaft*.068f,tip,.023f,wood);
                m.surface = wood;
                m.beam(tip-shaft*.32f,tip+shaft*.24f,{0,0,.088f},{0,.018f,0});
            }
        } else {
            const bool barge = kind == BoatKind::Transport;
            m.box(seat-glm::vec3(0,.255f,0),{.3f,.255f,.24f});
            const float top = seat.y+1.12f, w = barge ? 1.18f : .95f;
            m.surface = {Material::TrimPaint,{.85f,.85f,.73f}};
            m.box({0,top,seat.z},{w,.055f,.99f});
            m.box(seat+glm::vec3(0,.02f,.55f),{w-.1f,.26f,.19f});
            for (float x : {-1.f,1.f}) {
                for (float z : {-.85f,.76f})
                    m.box({x*(w-.12f),top-.85f,seat.z+z},{.044f,.85f,.044f});
                m.box({x*(w-.12f),seat.y-.1f,seat.z},{.05f,.4f,.83f});
            }
            if (crew) {
                const auto centre=(hands[0]+hands[1])*.5f;
                const auto radius=(hands[0]-hands[1])*.5f;
                const auto up=glm::normalize(glm::vec3(0,1,.32f))*glm::length(radius);
                rod(m.vertices(),seat+glm::vec3(0,.23f,.47f),centre,.04f,metal);
                for (int i=0;i<16;++i) {
                    const auto rim=[&](float a){return centre+radius*std::cos(a)+up*std::sin(a);};
                    const auto point=rim(i*.39269908f);
                    rod(m.vertices(),point,rim((i+1)*.39269908f),.016f,metal);
                    if (i%4==0) rod(m.vertices(),centre,point,.009f,metal);
                }
            }
            m.surface = metal;
            m.cylinder({.38f,top,seat.z},.036f,barge?.6f:1.55f,8);
            if (barge) {
                // A low timber load on bearers with ratchet straps and a clear side deck.
                m.surface = wood;
                for (float z : {-1.f,.85f,2.7f}) m.box({0,1.04f,z},{1.23f,.06f,.078f});
                for (int layer=0;layer<4;++layer) {
                    const float y=1.167f+.138f*layer, width=layer==3?.76f:1.04f;
                    m.surface = {Material::FloorBoards,glm::vec3(.69f,.49f,.297f)*(.83f+.07f*layer)};
                    if (lod) m.box({0,y,.93f},{width,.067f,2.28f});
                    else {
                        const int count=layer==3?6:8;
                        for (int j=0;j<count;++j) {
                            const float x=width*((2.f*j+1)/count-1);
                            m.box({x,y,.93f+r.uniform(-.061f,.061f)},{width/count-.004f,.067f,2.28f});
                        }
                    }
                }
                for (float z : {-.77f,2.46f}) {
                    m.surface = {Material::Rubber,{.184f,.149f,.088f}};
                    m.box({0,1.66f,z},{.78f,.012f,.04f});
                    for (float x : {-1.f,1.f}) {
                        m.beam({x*.77f,1.66f,z},{x*1.065f,1.52f,z},{.005f,.011f,0},{0,0,.04f});
                        m.beam({x*1.065f,1.52f,z},{x*1.14f,.98f,z},{.011f,.002f,0},{0,0,.04f});
                    }
                }
            } else {
                m.box({.38f,top+1.25f,seat.z},{.53f,.033f,.033f});
                for (float x : {-1.f,1.f}) {
                    m.surface = wood;
                    m.box({x*.48f,1.06f,-1.65f},{.43f,.24f,.37f});
                    m.surface = metal;
                    m.beam({x*.95f,.8f,-2.f},{x*1.58f,2.4f,-3.88f},{.018f,0,0},{0,0,.018f});
                    m.surface = orange;
                    for (float z : {-2.15f,-1.53f,-.9f}) m.cylinder({x*1.33f,.34f,z},.13f,.61f,8);
                }
            }
        }
        return;
    }
    if (cargo) {
        cabin(m, {0, 12.5f, -47}, {8.3f, 7.3f, 8});
        m.surface = {Material::TrimPaint, paint};
        // The funnel runs all the way down to the engine room aft of the bridge.
        m.box({-3.5f, 13.6f, -61}, {2.2f, 8.4f, 2.2f});
        m.surface = {Material::TrimPaint, {.085f, .095f, .11f}};
        m.box({-3.5f, 21.3f, -61}, {2.27f, .76f, 2.27f});
        for (float x : {-4.44f,-2.56f}) m.cylinder({x,22.f,-61.f},.68f,1.18f,8);
        for (int row = -2; row <= 2; ++row)
            for (int col = 0; col < 7; ++col)
                for (unsigned tier = 0, top = 2 + r.below(3); tier < top; ++tier) {
                    m.surface = {Material::CorrugatedSteel, colours[r.below(colours.size())]};
                    m.box({float(row) * 3.75f, 6.46f + float(tier) * 2.52f, -28 + float(col) * 12.25f}, {1.19f, 1.25f, 6.05f});
                }
    } else if (kind == BoatKind::Motor) {
        m.surface = {Material::TrimPaint, {0.86f, 0.87f, 0.83f}};
        m.box({0, 0.85f, 0.62f}, {0.39f, 0.33f, 0.32f});
        m.surface = {Material::CarGlass, {0.48f, 0.63f, 0.69f}};
        const glm::vec3 p(-0.41f, 1.14f, 0.91f), q(0.41f, 1.14f, 0.91f);
        const glm::vec3 rise(0.0f, 0.25f, -0.16f);
        panel(m, p, q, q + rise, p + rise, {0, 0, 1});
        panel(m, q, p, p + rise, q + rise, {0, 0, -1});
        m.surface = {Material::Rubber, {0.23f, 0.25f, 0.25f}};
        m.box({0, 0.91f, -0.68f}, {0.34f, 0.075f, 0.27f});
        m.box({0, 1.09f, -0.93f}, {0.34f, 0.20f, 0.065f});
        if (lod < 2) {
            const auto hub = kMotorWheel;
            m.beam(hub, {0.0f, 1.13f, 0.36f}, {0.045f, 0, 0}, {0, 0.05f, 0});
            m.box(hub, {0.025f, 0.12f, 0.022f});
            for (int i = 0; i < 10; ++i) {
                const float a = float(i) * 0.6283185f, b = float(i + 1) * 0.6283185f;
                const glm::vec3 u(std::cos(a), std::sin(a), 0), v(std::cos(b), std::sin(b), 0);
                m.beam(hub + u * kMotorWheelRadius, hub + v * kMotorWheelRadius, u * 0.023f, {0, 0, 0.024f});
            }
        }
        if (detailed) {
            m.surface = {Material::TrimPaint, {0.11f, 0.12f, 0.13f}};
            m.box({0, 1.12f, 0.27f}, {.31f, .065f, .043f});
            m.surface = {Material::Lamp, {.12f, .28f, .26f}};
            for (int i = -1; i <= 1; ++i)
                m.box({float(i) * .10f, 1.135f, .224f}, {.023f, .025f, .005f});
            m.surface = {Material::Aluminum, {.36f, .39f, .40f}};
            m.beam({.39f, .85f, .19f}, {.42f, 1.07f, .27f}, {.036f, 0, 0}, {0, 0, .028f});
        }
        m.surface = {Material::Rubber, {0.19f, 0.20f, 0.2f}};
        m.box({0, 0.47f, -3.27f}, {0.24f, 0.61f, 0.35f});
    } else {
        cabin(m, {0, 0.98f, 0.32f}, {0.76f, 0.20f, 1.23f});
        m.surface = {Material::Aluminum, glm::vec3(0.7f)};
        m.box({0, 5.0f, 0.78f}, {0.055f, 4.1f, 0.055f});
        if (lod < 2) m.box({0, 2.0f, -0.78f}, {0.042f, 0.042f, 1.55f});
        m.surface = {Material::Cloth, {0.82f, 0.85f, 0.83f}};
        const glm::vec3 a(0.05f, 8.8f, 0.7f), b(0.12f, 2.05f, 0.7f), c(0.24f, 2.05f, -2.31f);
        m.tri(a, b, c, {0, 0}, {0, 1}, {1, 1});
        m.tri(a, c, b, {0, 0}, {1, 1}, {0, 1});
        const glm::vec3 head(0.0f, 7.65f, 0.86f), tack(0.0f, 1.26f, 3.78f), clew(0.18f, 2.0f, 1.19f);
        m.surface = {Material::Cloth, {0.88f, 0.86f, 0.78f}};
        m.tri(head, tack, clew, {0, 0}, {1, 1}, {0, 1});
        m.tri(head, clew, tack, {0, 0}, {0, 1}, {1, 1});
        if (lod < 2) {
            m.surface = {Material::Aluminum, {0.54f, 0.56f, 0.54f}};
            for (float side : {-1.0f, 1.0f}) {
                m.beam({side * 1.08f, 0.91f, -0.10f}, {0, 6.45f, 0.78f}, {0.012f, 0, 0}, {0, 0, 0.012f});
                m.box({side * 1.02f, 1.18f, -2.44f}, {0.026f, 0.026f, 0.78f});
                for (float z : {-3.13f, -1.72f}) m.box({side * 1.02f, 1.02f, z}, {0.022f, 0.17f, 0.022f});
            }
        }
    }
}

}                  

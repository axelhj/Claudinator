#include "gen/boat.hpp"

#include "mesh.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>

namespace gen {
namespace {

void panel(MeshBuilder& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 outward) {
    if (glm::dot(glm::cross(b - a, c - a), outward) < 0.0f) std::swap(b, d);
    m.quad(a, b, c, d, {0, 0}, {1, 0}, {1, 1}, {0, 1});
}

void hull(MeshBuilder& mesh, BoatSize size, glm::vec3 tone, bool cargo) {
    struct Section { float z, width, lift; };
    const std::array<Section, 5> sections{{
        {-0.50f, cargo ? 0.82f : 0.65f, 0.18f}, {-0.32f, 0.98f, 0.0f},
        {0.14f, 1.0f, 0.0f}, {0.38f, 0.76f, 0.18f}, {0.50f, 0.07f, 0.85f}}};
    const auto pt = [&](const Section& s, float side, int level) {
        const float y = level == 0 ? -size.draft * (1.0f - s.lift) : level == 1 ? 0.0f : size.deck + s.lift * size.deck * 0.25f;
        const float width = level == 0 ? (cargo ? 0.78f : 0.36f) : level == 1 ? 0.93f : 1.0f;
        return glm::vec3(side * size.beam * 0.5f * s.width * width, y, s.z * size.length);
    };
    for (std::size_t k = 1; k < sections.size(); ++k) {
        const auto a = sections[k - 1], b = sections[k];
        for (const float side : {-1.0f, 1.0f})
            for (int l = 0; l < 2; ++l) {
                mesh.surface = {Material::TrimPaint, l == 0 ? glm::vec3(0.26f, 0.042f, 0.026f) : tone};
                panel(mesh, pt(a, side, l), pt(b, side, l), pt(b, side, l + 1), pt(a, side, l + 1), {side, 0, 0});
            }
        mesh.surface = {Material::StandingSeam, cargo ? glm::vec3(0.27f, 0.29f, 0.29f) : glm::vec3(0.78f, 0.7f, 0.54f)};
        panel(mesh, pt(a, -1, 2), pt(a, 1, 2), pt(b, 1, 2), pt(b, -1, 2), {0, 1, 0});
        mesh.surface = {Material::TrimPaint, glm::vec3(0.26f, 0.042f, 0.026f)};
        panel(mesh, pt(a, -1, 0), pt(a, 1, 0), pt(b, 1, 0), pt(b, -1, 0), {0, -1, 0});
    }
    for (const auto& end : {sections.front(), sections.back()})
        for (int l = 0; l < 2; ++l) {
            mesh.surface = {Material::TrimPaint, l == 0 ? glm::vec3(0.26f, 0.042f, 0.026f) : tone};
            panel(mesh, pt(end, -1, l), pt(end, 1, l), pt(end, 1, l + 1), pt(end, -1, l + 1), {0, 0, end.z});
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

}  // namespace

BoatSize boatSize(BoatKind kind) {
    switch (kind) {
        case BoatKind::Freighter: return {158.0f, 24.0f, 7.0f, 5.2f};
        case BoatKind::Motor: return {6.6f, 2.45f, 0.56f, 0.78f};
        case BoatKind::Sail: return {8.8f, 2.6f, 1.35f, 0.87f};
    }
    return {};
}

void addBoat(MeshBuilder& m, BoatKind kind, std::uint64_t seed, int lod) {
    constexpr std::array<glm::vec3, 5> colours{{{0.25f, 0.42f, 0.49f}, {0.52f, 0.19f, 0.10f},
        {0.21f, 0.31f, 0.19f}, {0.32f, 0.45f, 0.55f}, {0.64f, 0.33f, 0.12f}}};
    Rng r(seed);
    const auto size = boatSize(kind);
    const bool cargo = kind == BoatKind::Freighter;
    const auto paint = colours[r.below(colours.size())];
    hull(m, size, cargo ? paint * 0.68f : glm::mix(paint, glm::vec3(0.92f), 0.57f), cargo);
    if (cargo) {
        cabin(m, {0, 12.5f, -47}, {8.3f, 7.3f, 8});
        m.surface = {Material::TrimPaint, paint};
        m.box({-3.5f, 16, -61}, {2.2f, 6, 2.2f});
        for (int row = -2; row <= 2; ++row)
            for (int col = 0; col < 7; ++col)
                for (unsigned tier = 0, top = 2 + r.below(3); tier < top; ++tier) {
                    m.surface = {Material::CorrugatedSteel, colours[r.below(colours.size())]};
                    m.box({float(row) * 3.75f, 6.46f + float(tier) * 2.52f, -28 + float(col) * 12.25f}, {1.19f, 1.25f, 6.05f});
                }
    } else if (kind == BoatKind::Motor) {
        cabin(m, {0, 1.12f, -0.02f}, {0.77f, 0.37f, 0.68f});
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
    }
}

}  // namespace gen

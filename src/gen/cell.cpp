#include "gen/cell.hpp"

#include "rng.hpp"

#include <algorithm>
#include <array>

namespace gen {
namespace {

constexpr int kLotsPerSide = grid::kCellTiles / kLotPitch;
constexpr float kFloor = 3.5f;  // m per storey

struct Box {
    bool present = false;
    glm::vec2 min{0.0f}, max{0.0f};  // cell-local xz footprint
    float height = 0.0f;
    Surface side{Material::Concrete}, roof{Material::Concrete};
    glm::vec2 penthouse{0.0f};  // LOD0 rooftop box: half extents (0 = none)
};

struct Style {
    float build;  // chance the lot has a box
    int minFloors, maxFloors;
    float minInset, maxInset;  // m from the lot edge
};
constexpr std::array<Style, 5> kStyles{{
    {0.95f, 9, 32, 1.0f, 3.0f},  // Downtown
    {0.90f, 4, 13, 1.5f, 4.0f},  // Office
    {0.80f, 2, 3, 3.0f, 6.0f},   // Residential
    {0.70f, 2, 4, 0.5f, 1.5f},   // Industrial
    {0.08f, 1, 2, 5.0f, 8.0f},   // Rural
}};

constexpr std::array<glm::vec3, 5> kPastels{{{0.95f, 0.80f, 0.78f},
                                              {0.78f, 0.88f, 0.95f},
                                              {0.95f, 0.92f, 0.72f},
                                              {0.80f, 0.93f, 0.82f},
                                              {0.96f, 0.96f, 0.94f}}};

void pickSurfaces(Rng& r, grid::Zone zone, Box& b) {
    switch (zone) {
        case grid::Zone::Downtown: b.side = {Material::Glass, {0.75f, 0.85f, 0.9f}}; break;
        case grid::Zone::Office:
            b.side = r.chance(0.5f) ? Surface{Material::Concrete} : Surface{Material::Aluminum};
            break;
        case grid::Zone::Residential:
            b.side = r.chance(0.7f) ? Surface{Material::Clapboard, r.pick(kPastels)}
                                    : Surface{Material::Brick};
            b.roof = {Material::Shingles};
            break;
        case grid::Zone::Industrial: b.side = {Material::CorrugatedSteel}; break;
        case grid::Zone::Rural:
            b.side = {Material::Clapboard, {0.62f, 0.2f, 0.16f}};  // barn red
            b.roof = {Material::StandingSeam, {0.45f, 0.62f, 0.52f}};
            break;
    }
}

// Every draw happens whether or not the lot is built, so each lot's stream is fixed.
Box makeBox(std::uint64_t seed, grid::CellCoord cell, int lx, int lz) {
    Rng r(rng::hash(seed, cell.x, cell.z, lz * kLotsPerSide + lx));
    const float tile = static_cast<float>(grid::kTileSize);
    const glm::vec2 lotMin = glm::vec2(lx * kLotPitch + 1, lz * kLotPitch + 1) * tile;
    const glm::vec2 lotMax = lotMin + glm::vec2(3.0f * tile);

    const glm::dvec2 centre = grid::cellOrigin(cell) + glm::dvec2((lotMin + lotMax) * 0.5f);
    const grid::Zone zone = grid::zoneAt(grid::tileAt(centre.x, centre.y));
    const Style& st = kStyles[static_cast<std::size_t>(zone)];

    Box b;
    b.present = r.chance(st.build) && glm::length(centre - grid::kTownCentre) >= kPlazaRadius;
    b.min = lotMin + glm::vec2(r.uniform(st.minInset, st.maxInset),
                               r.uniform(st.minInset, st.maxInset));
    b.max = lotMax - glm::vec2(r.uniform(st.minInset, st.maxInset),
                               r.uniform(st.minInset, st.maxInset));
    b.height = kFloor * static_cast<float>(r.range(st.minFloors, st.maxFloors)) + 1.0f;
    pickSurfaces(r, zone, b);
    const float shrink = r.uniform(0.2f, 0.4f);
    if (b.height > 20.0f) b.penthouse = (b.max - b.min) * 0.5f * shrink;
    return b;
}

// Four walls and a roof; no bottom face (it stands on the ground).
void addBuilding(std::vector<Vertex>& out, glm::vec2 min, glm::vec2 max, float y0, float y1,
                 const Surface& side, const Surface& roof) {
    const glm::vec2 c = (min + max) * 0.5f, h = (max - min) * 0.5f;
    const float hy = (y1 - y0) * 0.5f, cy = (y0 + y1) * 0.5f;
    const glm::vec3 x{h.x, 0, 0}, y{0, hy, 0}, z{0, 0, h.y};
    const glm::vec3 mid{c.x, cy, c.y};
    addQuad(out, mid + x, -z, y, side);
    addQuad(out, mid - x, z, y, side);
    addQuad(out, mid + z, x, y, side);
    addQuad(out, mid - z, -x, y, side);
    addQuad(out, mid + y, z, x, roof);
}

}  // namespace

std::vector<Vertex> generateCell(std::uint64_t seed, grid::CellCoord cell, int lod) {
    std::array<Box, kLotsPerSide * kLotsPerSide> boxes;
    for (int lz = 0; lz < kLotsPerSide; ++lz)
        for (int lx = 0; lx < kLotsPerSide; ++lx)
            boxes[lz * kLotsPerSide + lx] = makeBox(seed, cell, lx, lz);

    std::vector<Vertex> v;
    const float half = static_cast<float>(grid::kCellSize) * 0.5f;
    addQuad(v, {half, 0, half}, {0, 0, half}, {half, 0, 0}, {Material::Ground});

    if (lod < 2) {
        for (const Box& b : boxes) {
            if (!b.present) continue;
            addBuilding(v, b.min, b.max, 0.0f, b.height, b.side, b.roof);
            if (lod == 0 && b.penthouse.x > 0.0f) {
                const glm::vec2 c = (b.min + b.max) * 0.5f;
                const Surface concrete{Material::Concrete};
                addBuilding(v, c - b.penthouse, c + b.penthouse, b.height, b.height + 3.0f,
                            concrete, concrete);
            }
        }
        return v;
    }

    // LOD2: one box per 2×2 lots, covering them, with their area-weighted mean height and the
    // tallest one's surfaces. Reads as the same skyline from kilometres away.
    for (int gz = 0; gz < kLotsPerSide; gz += 2)
        for (int gx = 0; gx < kLotsPerSide; gx += 2) {
            glm::vec2 mn(1e9f), mx(-1e9f);
            float area = 0.0f, volume = 0.0f;
            const Box* tallest = nullptr;
            for (int dz = 0; dz < 2; ++dz)
                for (int dx = 0; dx < 2; ++dx) {
                    const Box& b = boxes[(gz + dz) * kLotsPerSide + gx + dx];
                    if (!b.present) continue;
                    mn = glm::min(mn, b.min);
                    mx = glm::max(mx, b.max);
                    const float a = (b.max.x - b.min.x) * (b.max.y - b.min.y);
                    area += a;
                    volume += a * b.height;
                    if (!tallest || b.height > tallest->height) tallest = &b;
                }
            if (!tallest) continue;
            const float h = std::max(volume / area, 3.0f);
            addBuilding(v, mn, mx, 0.0f, h, tallest->side, tallest->roof);
        }
    return v;
}

}  // namespace gen

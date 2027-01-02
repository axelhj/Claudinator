#pragma once

#include "grid.hpp"
#include "gen/terrain_drape.hpp"
#include "scene.hpp"
#include "noise.hpp"
#include "terrain.hpp"
#include "watershed.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {

inline float riverMoisture(const terrain::RiverSample& sample, double ground) {
    const double distance = std::max(sample.signedBankDistance, 0.0);
    return float((1.0 - glm::smoothstep(3.0, 48.0, distance)) *
                 (1.0 - glm::smoothstep(0.8, 8.0, ground - sample.surface)));
}

inline float riverMoisture(const terrain::Watershed& water, glm::dvec2 p, double ground) {
    const auto sample = water.sample(p);
    return sample ? riverMoisture(*sample, ground) : 0.0f;
}

inline glm::vec3 riverbankTint(const terrain::Watershed& water, glm::dvec2 p, double ground) {
    const auto sample = water.sample(p);
    if (!sample) return glm::vec3(1.0f);
    const float moisture = riverMoisture(*sample, ground);
    const double edge = 19. + 11. * noise::gradient(0xD171, p / 31.);
    const float silt = float((1.0 - glm::smoothstep(2.0, edge, std::abs(sample->signedBankDistance))) *
                             (1.0 - glm::smoothstep(0.3, 2.3, std::abs(ground - sample->surface))));
    const float dry = float(glm::smoothstep(-.4, .45, noise::gradient(0x51A7, p / 76.)));
    const auto mud = glm::mix(glm::vec3(.81f, .43f, .36f), glm::vec3(1.46f, .89f, .72f), dry);
    const auto tint = glm::mix(glm::vec3(.70f, .90f, .79f), mud, silt);
    return glm::mix(glm::vec3(1.0f), tint, moisture);
}

namespace river {

struct Vertex {
    glm::dvec3 position;
    double depth;
};

inline std::size_t clip(const std::array<Vertex, 9>& in, std::size_t n, std::array<Vertex, 9>& out,
                        unsigned axis, double edge, double side) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const auto a = in[i], b = in[(i + 1) % n];
        const double da = side * (a.position[axis] - edge), db = side * (b.position[axis] - edge);
        if (da >= 0.0) out[count++] = a;
        if (da == 0.0 || db == 0.0 || (da < 0.0) == (db < 0.0)) continue;
        const double t = da / (da - db);
        out[count] = {glm::mix(a.position, b.position, t), glm::mix(a.depth, b.depth, t)};
        out[count++].position[axis] = edge;
    }
    return count;
}

inline void addReach(std::vector<::Vertex>& out, const terrain::Watershed& water,
                     std::size_t i, glm::dvec2 origin, double size, bool fine) {
    const auto reaches = water.reaches();
    const auto& r = reaches[i];
    const auto end = origin + size;
    const auto d = r.to.position - r.from.position;
    if (glm::dot(d, d) < 1e-8) return;
    const double extent = 5.0 + 1.6 * std::max(r.from.halfWidth, r.to.halfWidth);
    const auto lo = glm::min(r.from.position, r.to.position) - extent;
    const auto hi = glm::max(r.from.position, r.to.position) + extent;
    if (glm::any(glm::greaterThanEqual(lo, end)) || glm::any(glm::lessThanEqual(hi, origin))) return;

    const auto direction = glm::normalize(d);
    const double length = glm::length(d);
    const auto section = [&](double t) {
        const auto centre = glm::mix(r.from.position, r.to.position, t);
        const auto offset = water.bankOffset(i, t);
        const double width = glm::dot(offset, glm::dvec2(-direction.y, direction.x));
        const double height = glm::mix(r.from.surface, r.to.surface, t);
        const double overlap = 1.0 + std::min(4.0, width * 0.35) / width;
        const auto vertex = [&](double across) {
            const auto p = centre + offset * across;
            const double depth = terrain::Watershed::channelDepth(r.kind, width, (std::abs(across) - 1.0) * width);
            const auto bed = water.sample(p);
            const double joinedDepth = bed && bed->id != r.id && std::abs(height - bed->surface) < 0.3 ?
                std::max(depth, height - bed->surface + bed->depth) : depth;
            return Vertex{{p.x, height, p.y}, joinedDepth};
        };

        return std::array{vertex(overlap), vertex(1.0), vertex(0.55), vertex(0.0), vertex(-0.55), vertex(-1.0), vertex(-overlap)};
    };
    const bool estuary = r.kind == terrain::Watercourse::River && r.to.surface < 1.15;
    const auto renderVertex = [&](const Vertex& v) -> ::Vertex {
        return {{float(v.position.x - origin.x), float(v.position.y), float(v.position.z - origin.y)},
                {float(direction.x * 0.125), 1.0f, float(direction.y * 0.125)},
                {float(v.depth), r.kind == terrain::Watercourse::Wetland ? 0.0f : 1.0f},
                {1.0f, 1.0f, 1.0f}, std::uint32_t(Material::LakeWater), estuary ? 1u : 0u};
    };
    const auto emit = [&](Vertex al, Vertex ar, Vertex bl, Vertex br) {
        std::array<Vertex, 9> face{al, ar, br, bl};
        std::array<Vertex, 9> scratch;
        auto n = clip(face, 4, scratch, 0, origin.x, 1.0);
        n = clip(scratch, n, face, 0, end.x, -1.0);
        n = clip(face, n, scratch, 2, origin.y, 1.0);
        n = clip(scratch, n, face, 2, end.y, -1.0);
        for (std::size_t k = 1; k + 1 < n; ++k) {
            const auto across = face[k + 1].position - face[0].position;
            const auto along = face[k].position - face[0].position;
            if (glm::cross(across, along).y <= 1e-8) continue;
            out.insert(out.end(), {renderVertex(face[0]), renderVertex(face[k + 1]), renderVertex(face[k])});
        }
    };
    // A reach interpolates its banks and water level linearly. Keep the
    // original samples on tile boundaries so different grids still meet.
    const bool distant = !fine && size >= 8192. && glm::all(glm::greaterThan(lo,origin)) &&
                         glm::all(glm::lessThan(hi,end));
    const int steps = std::max(1, int(std::ceil(length / (distant ? 72. : 6.))));
    auto from = section(0.0);


    const auto cap=[&](const terrain::RiverPoint& endPoint,bool spring) {
        const auto adjacent=water.reachesNear(endPoint.position);
        if (std::any_of(adjacent.begin(),adjacent.end(),[&](auto j) {
            const auto& next=reaches[j];
            return (spring ? next.to.position : next.from.position)==endPoint.position;
        })) return;
        const auto start=section(spring ? 0. : 1.);
        const auto outward=spring ? -direction : direction;
        auto previous=start;
        const int slices=distant ? 4 : 10;
        for (int j=1;j<=slices;++j) {
            auto row=start;
            const double angle=1.5707963267948966*j/slices;
            for (auto& v:row) {
                const auto p=glm::dvec2(v.position.x,v.position.z)-endPoint.position;
                const auto q=p*std::cos(angle)+outward*(std::sin(angle)*(endPoint.halfWidth+2.));
                const auto at=endPoint.position+q;
                v={{at.x,endPoint.surface,at.y},
                   terrain::Watershed::channelDepth(r.kind,endPoint.halfWidth,glm::length(q)-endPoint.halfWidth)};
            }
            for (std::size_t b=1;b<row.size();++b) {
                if (spring) emit(row[b-1],row[b],previous[b-1],previous[b]);
                else emit(previous[b-1],previous[b],row[b-1],row[b]);
            }
            previous=row;
        }
    };
    if (r.kind==terrain::Watercourse::River || r.kind==terrain::Watercourse::Stream) cap(r.from,true);
    if (r.kind==terrain::Watercourse::Stream) cap(r.to,false);
    for (int k = 1; k <= steps; ++k) {
        const double t=double(k)/steps;
        if (!distant && !fine && k != steps && k % 4) {
            const auto centre = glm::mix(r.from.position, r.to.position, t);
            const auto margin = glm::min(centre - origin, end - centre);
            const auto cell = centre / grid::kCellSize;
            const auto cellMargin = glm::abs(cell - glm::round(cell)) * grid::kCellSize;
            if (glm::all(glm::greaterThan(glm::min(margin,cellMargin),glm::dvec2(extent+24.)))) continue;
        }
        const auto to = section(t);
        for (std::size_t bank = 1; bank < from.size(); ++bank)
            emit(from[bank - 1], from[bank], to[bank - 1], to[bank]);
        from = to;
    }
}

// Beyond the detailed cells a 2–8 m brook is narrower than one
// terrain interval. Drape a pair of ribbons on the existing triangles
// so hills cannot hide sections between samples. Share the surveyed
// bank joins, and keep the angle and depth cues of the flowing water.
inline void distantBrook(std::vector<::Vertex>& out,const TerrainSurface& ground,
                         const terrain::Watershed& water,std::size_t i,glm::dvec2 origin) {
    const auto& r=water.reaches()[i];
    const auto a=r.from.position-origin,b=r.to.position-origin;
    const auto u=water.bankOffset(i,0.),v=water.bankOffset(i,1.);
    const auto d=b-a;
    if (glm::dot(d,d)<1.e-8) return;
    const auto axis=glm::normalize(d);
    const auto flow=glm::vec3(.125*axis.x,1.,.125*axis.y);
    for (double sign:{1.,-1.}) {
        drape::polygon(out,ground,{a,b,b+sign*v,a+sign*u},.11,[&](glm::dvec2 p,double y,glm::vec3) {
            const double t=glm::clamp(glm::dot(p-a,d)/glm::dot(d,d),0.,1.);
            const double width=glm::mix(r.from.halfWidth,r.to.halfWidth,t);
            const double edge=std::abs(drape::cross(axis,p-a))-width;
            const float depth=float(terrain::Watershed::channelDepth(r.kind,width,edge));
            return ::Vertex{{float(p.x),float(y),float(p.y)},flow,{depth,1.f},
                            {1,1,1},std::uint32_t(Material::LakeWater),0};
        });
    }
}
}

inline void addRiverSurface(std::vector<Vertex>& out, const terrain::Watershed& water, glm::dvec2 origin, double size,
                            bool fine = false,const TerrainSurface* ground=nullptr) {
    if (size <= terrain::Watershed::kLookupPitch) {
        for (const auto i : water.reachesNear(origin + size * 0.5)) river::addReach(out, water, i, origin, size, fine);
        return;
    }
    water.visit(origin,origin+size,[&](std::size_t i,const terrain::RiverReach& r) {
        // A two-metre spring has no resolvable bed on the 32 km and
        // 131 km grids. Keep the wide channels and their narrow sources.
        if (size>8192. && r.kind==terrain::Watercourse::Stream &&
            glm::distance(r.from.position,r.to.position)<100.) return;
        if (ground && size<=8192. && r.kind==terrain::Watercourse::Stream &&
            std::min(r.from.halfWidth,r.to.halfWidth)<=8.) {
            river::distantBrook(out,*ground,water,i,origin);
            return;
        }
        river::addReach(out,water,i,origin,size,fine);
    });
}

}                  

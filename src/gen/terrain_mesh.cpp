#include "gen/terrain_mesh.hpp"

#include "gen/city_ground.hpp"
#include "gen/bench_gravel.hpp"
#include "mountain_grade.hpp"
#include "quarry.hpp"
#include "terrain_lod.hpp"

#include <algorithm>
#include <array>
#include <limits>

namespace gen {
namespace {

constexpr std::array<int, 3> kQuads{32, 16, 8};
                                                                                           
constexpr std::array<float, 3> kSkirt{3.0f, 10.0f, 30.0f};

                                                
void tri(std::vector<Vertex>& out, const Vertex& a, Vertex b, Vertex c, glm::vec3 outward) {
    if (glm::dot(glm::cross(b.pos - a.pos, c.pos - a.pos), outward) < 0.0f) std::swap(b, c);
    out.push_back(a);
    out.push_back(b);
    out.push_back(c);
}

// A ledge cut through a rock face is locally flat. Use the existing
// fine slope channel to keep its exposed rubble across terrain LODs.
// Visit only nearby pass segments, with one soil probe per vertex.
void markShelves(std::vector<Vertex>& verts,const terrain::Island& land,const CityGround& city,
                 glm::dvec2 origin,double step,int n) {
    std::vector<bool> visited;
    const auto tile=[&](glm::dvec2 p){return glm::ivec2(glm::clamp(glm::floor(p/step),0.,double(n)));};
    constexpr double reach=town::kPassWidth*.5+town::kMountainApron+5.;
    for (const auto& ref:city.roads().roads) {
        const auto& road=*ref.road;
        if (!town::engineeredPass(road)) continue;
        double arc=0.;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto a=road.pts[k-1]-origin,b=road.pts[k]-origin;
            const double length=glm::length(b-a),base=arc;
            arc+=length;
            const auto lo=glm::min(a,b)-reach,hi=glm::max(a,b)+reach;
            if (hi.x<0. || hi.y<0. || lo.x>step*n || lo.y>step*n) continue;
            const auto first=tile(lo),last=tile(hi);
            const double level=road.gradeAt(base+.5*length);
            if (visited.empty()) visited.resize(verts.size());
            for (int j=first.y;j<=last.y;++j) for (int i=first.x;i<=last.x;++i) {
                const auto index=std::size_t(j)*(n+1)+i;
                auto& v=verts[index];
                if (visited[index] || v.pos.y<150.f || v.uv.x>.44f || std::abs(level-v.pos.y)>7.) continue;
                const auto p=glm::dvec2(i,j)*step;
                if (town::segmentDistance(p,a,b)>reach) continue;
                visited[index]=true;
                v.uv.x=std::max(v.uv.x,benchGravel(land,origin+p,v.pos.y));
            }
        }
    }
}

}              

int terrainQuads(int lod) { return kQuads[std::size_t(std::clamp(lod, 0, 2))]; }
float skirtDepth(int lod) { return kSkirt[std::size_t(std::clamp(lod, 0, 2))]; }

static int patchQuads(const terrain::Island& island, grid::CellCoord cell, int lod, int pondLod) {
    const auto origin = grid::cellOrigin(cell);
    if (const auto* q=island.quarryNear(cell)) {
        // Keep at least two terrain intervals on the near-vertical
        // wedge face. At eight metre spacing its lip becomes sawtoothed.
        return lod<=1 || q->hillside ? 64 : 32;
    }
    const auto& water = island.watershed();
    const double size = grid::kCellSize;
    const auto nearby = water.reachesNear(origin + size * 0.5);
    const bool riverBank = std::any_of(nearby.begin(), nearby.end(), [&](std::size_t i) {
        const auto& r = water.reaches()[i];
        if (r.kind == terrain::Watercourse::Wetland) return false;
        const double reach = 1.6 * std::max(r.from.halfWidth, r.to.halfWidth) + kTerrainEdgePitch;
        return glm::all(glm::greaterThan(glm::max(r.from.position, r.to.position) + reach, origin)) &&
               glm::all(glm::lessThan(glm::min(r.from.position, r.to.position) - reach, origin + size));
    });
    const auto mid=origin+size*.5;
    // The near grid is shared by the road surface, tyres, grass and
    // rendering. Keep the 8 m stitched perimeter for every resolution.
    const double altitude=island.ground(mid);
    int upland=terrainQuads(lod);
    if (altitude>325. && lod>=0 && lod<=2) {
        const terrain::ReliefSurvey patch(island,origin,size,4);
        // An 8 m sample interval on a smooth slope leaves roughly
        // (8/64)^2 of the measured displacement. Halve the interval
        // whenever that estimate exceeds eight centimetres.
        const int steps=patch.bend>20.48 ? 128 : patch.bend>5.12 ? 64 : 32;
        // A road cut can request the near grid in every distance band.
        // Keep its 4 m apron, but reserve the 2 m grid for close ridges.
        upland=std::min(steps>>lod,pondLod==0 ? 128 : 64);
    }
    // Preserve the shallow dune contour when the ordinary 16/32 m
    // grids would turn the sand line into a chain of straight chords.
    if (lod>0 && altitude<55. && std::abs(island.shore(mid))<size*1.25)
        upland=std::max(upland,32);
    if (riverBank) return std::max(upland,lod <= 1 ? 64 : 32);
    for (const auto i:island.ponds().near(mid)) {
        const auto& lake=island.ponds().all()[i];
        if (glm::distance(lake.centre,glm::clamp(lake.centre,origin,origin+size))<=lake.reach())
            return std::max(upland,pondLod==0 ? 64 : 32);
    }

    if (const auto* fields=island.ponds().field();fields && pondLod<=2) {
        bool wet=false;
        fields->visit(island,origin,size,[&](const auto&){wet=true;});
        // Keep even small ponds visible in the last ring of cells,
        // without coarsening the ground of an adjacent road cut.
        if (wet) return std::max(upland,64>>std::clamp(pondLod,0,2));
    }
    if (island.desert() && island.reliefWeight(mid)>0. && island.shore(mid)>0.)
        return std::max(upland,64 >> std::clamp(lod,0,2));
    if (altitude>325. || upland>terrainQuads(lod)) return upland;
    if (lod >= 0 && lod <= 2) {
        double low = altitude, high = low;
        const auto probe = [&](double x, double z) {
            const double y = island.ground(origin + glm::dvec2(x, z) * size);
            low = std::min(low, y);
            high = std::max(high, y);
        };
        for (int j : {0, 1}) for (int i : {0, 1}) probe(i, j);
        if (high > 70. && (high < 145. || high - low < 35.))
            for (int k : {0, 1}) { probe(.5, k); probe(k, .5); }
        if (high >= 145. && high - low >= 35.) return 64 >> lod;
    }
    return terrainQuads(lod);
}

int cellTerrainQuads(const terrain::Island& island, grid::CellCoord cell, int lod) {
    return patchQuads(island,cell,lod,lod);
}

double TerrainProbe::height(glm::dvec2 world) {
    const auto at = grid::cellAt(world.x,world.y);
    if (!n || cell != at) {
        cell = at;
        n = cellTerrainQuads(island,cell,0);
        i = -1;
    }
    const auto origin = grid::cellOrigin(cell);
    const double step = grid::kCellSize / n;
    const auto local = (world-origin)/step;
    const int x = std::clamp(int(local.x),0,n-1), z = std::clamp(int(local.y),0,n-1);
    if (i != x || j != z) {
        i = x;
        j = z;
        const auto corner = [&](int u,int v) {
            const int stride = std::max(1,n / grid::kCellTiles);
            const int dx = (v == 0 || v == n) ? u % stride : 0;
            const int dz = (u == 0 || u == n) ? v % stride : 0;
            const auto p = origin + glm::dvec2(u-dx,v-dz)*step;
            const double h = island.ground(p);
            if (!dx && !dz) return float(h);
            const auto axis = dx ? glm::dvec2(1,0) : glm::dvec2(0,1);
            return float(glm::mix(h,island.ground(p+axis*(stride*step)),double(dx+dz)/stride));
        };
        a = corner(i,j);
        b = corner(i+1,j);
        c = corner(i+1,j+1);
        d = corner(i,j+1);
    }
    const double u = local.x-i, v = local.y-j;
    return u+v <= 1. ? a+(b-a)*u+(d-a)*v : c+(d-c)*(1.-u)+(b-c)*(1.-v);
}

void addTerrain(std::vector<Vertex>& out, const terrain::Island& island, grid::CellCoord cell,
                int lod, const CityGround* city, TerrainSurface* surface) {
    const int groundLod = island.nearCut(cell) || (city && city->nearHighway()) ? 0 : lod;
    const int quads = patchQuads(island, cell, groundLod, lod);
    addTerrainPatch(out, island, grid::cellOrigin(cell), grid::kCellSize, quads, skirtDepth(lod),
                    lod > 0 ? 4.0 : 0.0, city, true, surface, std::max(1, quads / grid::kCellTiles),
                    lod>=0 && lod<=2 && quads>=(64>>lod) && groundLod==lod && (!city || !city->nearHighway()) &&
                    !island.quarryNear(cell) && island.ground(grid::cellOrigin(cell)+grid::kCellSize*.5)>=160.);
}

GroundGrid::GroundGrid(const terrain::Island& island, glm::dvec2 origin, double step, int n, int edgeStride, int margin)
    : top(-std::numeric_limits<double>::infinity()), border(margin), width(n + 1 + 2 * margin),
      heights(std::size_t(width) * width) {
    for (int j = -border; j <= n + border; ++j)
        for (int i = -border; i <= n + border; ++i) {
            const double g = island.ground(origin + glm::dvec2(i, j) * step);
            heights[index(i, j)] = g;
            if (i >= 0 && j >= 0 && i <= n && j <= n) top = std::max(top, g);
        }
    if (edgeStride > 1) {
        const auto edge = [&](int side, int k) -> double& {
            const int i = side < 2 ? k : (side == 2 ? 0 : n);
            const int j = side >= 2 ? k : (side == 0 ? 0 : n);
            return heights[index(i, j)];
        };
        for (int side = 0; side < 4; ++side)
            for (int k = 1; k < n; ++k) {
                const int start = k - k % edgeStride;
                if (start != k) edge(side, k) = glm::mix(edge(side, start), edge(side, start + edgeStride),
                                                         double(k - start) / edgeStride);
            }
    }
}

void addTerrainPatch(std::vector<Vertex>& out, const terrain::Island& island, glm::dvec2 origin, double size,
                     int n, float skirtDown, double fineStep, const CityGround* city, bool stitchCells,
                     TerrainSurface* surface, int edgeStride, bool mountain, double farEdgePitch) {
    const double step = size / n;
    if (farEdgePitch > 0.) edgeStride = std::max(1, int(farEdgePitch / step));
    if (surface) {
        surface->n = n;
        surface->step = step;
    }
    const GroundGrid H(island, origin, step, n, edgeStride, mountain ? 2 : 1);
    if (H.top < -kTerrainSkipDepth) return;
    std::vector<Vertex> verts(std::size_t(n + 1) * (n + 1));
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i) {
            const glm::vec3 normal = glm::normalize(glm::vec3(float(H(i - 1, j) - H(i + 1, j)),
                                                              float(2.0 * step),
                                                              float(H(i, j - 1) - H(i, j + 1))));
            const glm::vec3 pos(float(i * step), float(H(i, j)), float(j * step));
            float fine = 1.0f - normal.y;
            if (fineStep > 0.0) {
                const glm::dvec2 p = origin + glm::dvec2(i, j) * step;
                const auto g = [&](double dx, double dz) {
                    return island.ground(p + glm::dvec2(dx, dz) * fineStep);
                };
                fine = 1.0f - glm::normalize(glm::vec3(float(g(-1, 0) - g(1, 0)), float(2.0 * fineStep),
                                                       float(g(0, -1) - g(0, 1)))).y;
            }
            const float paved = city ? city->paved(origin + glm::dvec2(i, j) * step) : 0.0f;
            verts[std::size_t(j) * (n + 1) + i] = {pos, normal, {fine, paved}, glm::vec3(1.0f),
                                                  std::uint32_t(Material::Ground), 0};
        }
    if (city && H.top>150.) markShelves(verts,island,*city,origin,step,n);
    // Each fine point lies on a parent vertex or the midpoint of a parent
    // triangle edge. Pack that target in the spare ground attribute. The
    // outer edge already follows the common 8 m border and must stay put.
    if (mountain) {
        const auto parentNormal = [&](int i,int j) {
            return glm::normalize(glm::vec3(float(H(i-2,j)-H(i+2,j)),float(4.*step),float(H(i,j-2)-H(i,j+2))));
        };
        for (int j=0;j<=n;++j) for (int i=0;i<=n;++i) {
            auto& v=verts[std::size_t(j)*(n+1)+i];
            const int dx=i&1, dz=j&1;
            const int x=i-dx, y=j+dz, u=i+dx, w=j-dz;
            const double height=.5*(H(x,y)+H(u,w));
            const bool edge=!i || !j || i==n || j==n;
            const int delta=edge ? 0 : int(std::round((height-v.pos.y)*32.));
            const auto normal=glm::normalize(parentNormal(x,y)+parentNormal(u,w));
            const auto encode=[&](float a){return std::uint32_t(std::round(127.f*a/(1.f+normal.y)+128.f));};
            v.windowId=0x60000000u | (std::uint32_t(std::clamp(delta,-2048,2047)+2048)<<16) |
                       (encode(normal.x)<<8) | encode(normal.z);
        }
    }
    const auto at = [&](int i, int j) -> const Vertex& {
        return verts[std::size_t(j) * (n + 1) + std::size_t(i)];
    };

                                                                                  
                                                                                
    const double pitch = stitchCells ? kTerrainEdgePitch : farEdgePitch;
    const int parts = pitch > 0. ? std::max(1, int(step / pitch)) : 1;
    const int stride = stitchCells ? int(grid::kCellSize / step) : n;
    const int samples = n * parts + 1;
    std::array<std::vector<float>, 2> edgeHeights;
    if (parts > 1)
        for (int axis = 0; axis < 2; ++axis) {
            auto& heights = edgeHeights[std::size_t(axis)];
            heights.resize(std::size_t(n / stride + 1) * samples);
            for (int line = 0; line <= n / stride; ++line)
                for (int k = 1; k < samples; ++k) {
                    if (k % parts == 0) continue;
                    const double along = k * pitch, across = line * stride * step;
                    const glm::dvec2 p = origin + (axis == 0 ? glm::dvec2(across, along) : glm::dvec2(along, across));
                    heights[std::size_t(line * samples + k)] = float(island.ground(p));
                }
        }
    const auto mixVertex = [](const Vertex& a, const Vertex& b, float t) {
        Vertex v = a;
        v.pos = glm::mix(a.pos, b.pos, t);
        v.normal = glm::normalize(glm::mix(a.normal, b.normal, t));
        v.uv = glm::mix(a.uv, b.uv, t);
        return v;
    };
    const auto edgePoint = [&](const Vertex& a, const Vertex& b, int k, int count) {
        if (k == count) return b;
        Vertex v = mixVertex(a, b, float(k) / float(count));
        const int axis = a.pos.x == b.pos.x ? 0 : 1;
        const int line = int((axis == 0 ? v.pos.x : v.pos.z) / (stride * step));
        const int along = int(v.pos[axis == 0 ? 2 : 0] / pitch);
        v.pos.y = edgeHeights[std::size_t(axis)][std::size_t(line * samples + along)];
        return v;
    };
    const auto stitched = [&](const std::array<Vertex, 3>& corners, const std::array<int, 3>& spans) {
        int split = -1, splitCount = 0;
        for (int k = 0; k < 3; ++k)
            if (spans[k] > 1) split = k, ++splitCount;
        if (splitCount == 0) {
            out.insert(out.end(), corners.begin(), corners.end());
            return;
        }
        const Vertex centre = splitCount == 1 ? corners[(split + 2) % 3] :
            mixVertex(mixVertex(corners[0], corners[1], .5f), corners[2], 1.0f / 3.0f);
        for (int k = 0; k < 3; ++k) {
            if (splitCount == 1 && k != split) continue;
            const Vertex& a = corners[k];
            const Vertex& b = corners[(k + 1) % 3];
            Vertex prev = a;
            for (int j = 1; j <= spans[k]; ++j) {
                const Vertex next = edgePoint(a, b, j, spans[k]);
                out.insert(out.end(), {centre, prev, next});
                prev = next;
            }
        }
    };
    out.reserve(out.size() + std::size_t(n) * n * 6 + std::size_t(n) * 24);
    if (surface) surface->quadOffsets.reserve(std::size_t(n) * n + 1);
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {                                      
            if (surface) surface->quadOffsets.push_back(out.size());
            const Vertex &a = at(i, j), &b = at(i + 1, j), &c = at(i + 1, j + 1), &d = at(i, j + 1);
            const int left = i % stride == 0 ? parts : 1, right = (i + 1) % stride == 0 ? parts : 1;
            const int top = j % stride == 0 ? parts : 1, bottom = (j + 1) % stride == 0 ? parts : 1;
            if (farEdgePitch > 0.) {
                const auto [low, high] = std::minmax({a.pos.y, b.pos.y, c.pos.y, d.pos.y});
                if (high > 120.f && high - low > step * .15) {
                    const double h = island.ground(origin + glm::dvec2(i + .5, j + .5) * step);
                    const double ac = std::abs(h - .5 * (a.pos.y + c.pos.y));
                    const double bd = std::abs(h - .5 * (b.pos.y + d.pos.y));
                    if (std::min(ac, bd) > .04 * step) {
                        auto mid = mixVertex(mixVertex(a, c, .5f), mixVertex(b, d, .5f), .5f);
                        mid.pos.y = float(h);
                        stitched({a, d, mid}, {left, 1, 1});
                        stitched({d, c, mid}, {bottom, 1, 1});
                        stitched({c, b, mid}, {right, 1, 1});
                        stitched({b, a, mid}, {top, 1, 1});
                        continue;
                    }
                    if (ac < bd) {
                        stitched({a, d, c}, {left, bottom, 1});
                        stitched({a, c, b}, {1, right, top});
                        continue;
                    }
                }
            }
            if (parts == 1) out.insert(out.end(), {a, d, b, b, d, c});
            else {
                stitched({a, d, b}, {left, 1, top});
                stitched({b, d, c}, {1, bottom, right});
            }
        }
    if (surface) surface->quadOffsets.push_back(out.size());

                                                                                        
                        
    const float depth = skirtDown;
    const auto skirt = [&](auto edge, glm::vec3 outward) {
        for (int k = 0; k < n; ++k) {
            Vertex p = edge(k);
            for (int j = 1; j <= parts; ++j) {
                const Vertex q = edgePoint(edge(k), edge(k + 1), j, parts);
                Vertex pd = p, qd = q;
                pd.pos.y -= depth;
                qd.pos.y -= depth;
                tri(out, p, q, qd, outward);
                tri(out, p, qd, pd, outward);
                p = q;
            }
        }
    };
    skirt([&](int k) -> const Vertex& { return at(k, 0); }, {0, 0, -1});
    skirt([&](int k) -> const Vertex& { return at(k, n); }, {0, 0, 1});
    skirt([&](int k) -> const Vertex& { return at(0, k); }, {-1, 0, 0});
    skirt([&](int k) -> const Vertex& { return at(n, k); }, {1, 0, 0});
}

}                  

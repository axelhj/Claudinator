#include "map_image.hpp"
#include "esplanade.hpp"
#include "map_relief.hpp"
#include "map_footprints.hpp"
#include "mountain_grade.hpp"
#include "rural_surface.hpp"

#include "terrain.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace town {

glm::dvec2 mapPixel(glm::dvec2 p, int size, double half) { return (p + half) * (size / (2.0 * half)); }
glm::dvec2 mapWorld(glm::dvec2 px, int size, double half) { return px * (2.0 * half / size) - half; }

std::vector<std::uint8_t> mapImage(const Plan& plan, int size, double half, glm::dvec2 origin, MapDetail detail) {
    const auto mapPixel = [&](glm::dvec2 p, int n) { return town::mapPixel(p - origin, n, half); };
    const auto mapWorld = [&](glm::dvec2 px, int n) { return origin + town::mapWorld(px, n, half); };
    auto out=mapRelief(plan.island(),size,half,origin);
    const auto blend = [&](int x, int y, glm::dvec3 c, double a) {
        if (x < 0 || y < 0 || x >= size || y >= size) return;
        std::uint8_t* v = &out[(std::size_t(y) * std::size_t(size) + std::size_t(x)) * 4];
        for (int k = 0; k < 3; ++k) v[k] = std::uint8_t(std::clamp(glm::mix(v[k] / 255.0, c[k], a), 0.0, 1.0) * 255.0 + 0.5);
    };
    constexpr std::array<glm::dvec3, std::size_t(District::Count)> districts{{
        {0.0, 0.0, 0.0}, {0.78, 0.42, 0.54}, {0.64, 0.46, 0.58}, {0.89, 0.62, 0.29},
        {0.90, 0.77, 0.51}, {0.69, 0.70, 0.51}, {0.38, 0.64, 0.48}, {0.56, 0.56, 0.64},
        {0.35, 0.61, 0.69}, {0.66, 0.68, 0.78}, {0.64, 0.55, 0.32}
    }};
    for (const auto& entry : plan.metro().districts()) {
        const DistrictTile& tile = entry.second;
        const glm::dvec2 start = glm::dvec2(tile.cell) * kLayoutSize;
        const glm::ivec2 lo(glm::clamp(glm::ceil(mapPixel(start, size) - 0.5), 0.0, double(size)));
        const glm::ivec2 hi(glm::clamp(glm::ceil(mapPixel(start + kLayoutSize, size) - 0.5), 0.0, double(size)));
        for (int y = lo.y; y < hi.y; ++y)
            for (int x = lo.x; x < hi.x; ++x) blend(x, y, districts[std::size_t(tile.use)], 0.65 * plan.metro().builtCoverage(mapWorld({x + .5, y + .5}, size)));
    }
                                                  
    const auto visible = [&](glm::dvec2 a, glm::dvec2 b) {
        return glm::all(glm::lessThanEqual(a, origin + half)) &&
               glm::all(glm::greaterThanEqual(b, origin - half));
    };
    const auto lakeShape=[&](const terrain::Pond& pond) {
        const double r = pond.reach();
        if (!visible(pond.centre - r, pond.centre + r)) return;
        const auto lo = glm::ivec2(glm::clamp(glm::floor(mapPixel(pond.centre - r, size)), 0., double(size)));
        const auto hi = glm::ivec2(glm::clamp(glm::ceil(mapPixel(pond.centre + r, size)), 0., double(size)));
        for (int y = lo.y; y < hi.y; ++y) for (int x = lo.x; x < hi.x; ++x) {
            const auto bank = pond.bank(mapWorld({x + .5, y + .5}, size));
            if (bank < 0.) blend(x, y, {.19,.53,.69}, 1.);
            else if (plan.island().desert() && bank<40.) blend(x,y,{.38,.49,.21},1.-glm::smoothstep(8.,40.,bank));
        }
    };
    for (const auto& pond:plan.island().ponds().all()) lakeShape(pond);
    if (const auto* pools=plan.island().ponds().field();pools && half<=8192. && 2.*half/size<=24.)
        pools->visit(plan.island(),origin-half,2.*half,lakeShape);
    const auto paintPlot = [&](const Plot& p) {
        const double reach = std::max(p.size.x, p.size.y);
        if (!visible(p.centre - reach, p.centre + reach)) return;
        glm::dvec2 lo(1e18), hi(-1e18);
        for (int k = 0; k < 4; ++k) lo = glm::min(lo, mapPixel(p.corner(k), size)), hi = glm::max(hi, mapPixel(p.corner(k), size));
        for (int y = std::max(0, int(std::floor(lo.y))); y <= std::min(size - 1, int(std::ceil(hi.y))); ++y)
            for (int x = std::max(0, int(std::floor(lo.x))); x <= std::min(size - 1, int(std::ceil(hi.x))); ++x) {
                const glm::dvec2 d = mapWorld({x + 0.5, y + 0.5}, size) - p.centre;
                if (std::abs(glm::dot(d, p.right())) > p.size.x * 0.5 || std::abs(glm::dot(d, p.front)) > p.size.y * 0.5) continue;
                blend(x, y, p.square ? glm::dvec3(0.9, 0.88, 0.82) : glm::dvec3(0.74, 0.72, 0.68), 0.75);
            }
    };
    for (const Plot& p : plan.plots()) paintPlot(p);


    if (half <= 12000. && 2.*half/size <= 12.) {
        const auto first = layoutAt(origin-half), last = layoutAt(origin+half);
        for (int z=first.y; z<=last.y; ++z) for (int x=first.x; x<=last.x; ++x) {
            const glm::ivec2 cell(x, z);
            if (const auto tile = plan.villageAt(cell) >= 0 ? plan.layout(cell) : plan.countryVillage(cell))
                for (const auto& plot : tile->plots) paintPlot(plot);
        }
    }
                                                                                         
    const double texel = 2.0 * half / size;
    if (texel<=1. && half<=256.) mapFootprints(plan,size,texel,origin,blend);
                                                                          
    for (const Airfield& a : plan.airfields()) {
        const double reach = a.length * 0.5 + a.apronTo() + texel;
        const glm::dvec2 lo = mapPixel(a.centre - reach, size), hi = mapPixel(a.centre + reach, size);
        for (int y = std::max(0, int(std::floor(lo.y))); y <= std::min(size - 1, int(std::ceil(hi.y))); ++y)
            for (int x = std::max(0, int(std::floor(lo.x))); x <= std::min(size - 1, int(std::ceil(hi.x))); ++x) {
                const glm::dvec2 q = a.local(mapWorld({x + 0.5, y + 0.5}, size));
                const double slack = texel * 0.5;
                const bool cross=a.widebodyAirport() && std::abs(q.x-hub::crossU)<=hub::halfWidth+slack &&
                                 std::abs(q.y)<=hub::halfLength;
                if (cross || (std::abs(q.x) <= a.length * 0.5 && std::abs(q.y) <= a.width * 0.5 + slack)) blend(x, y, glm::dvec3(0.3), 1.0);
                else if (a.widebodyAirport() && hub::paved(q,0.)) blend(x,y,glm::dvec3(.62,.61,.58),.9);
                else if (std::abs(q.x) <= a.apronHalf() && q.y > a.apronFrom() && q.y <= a.apronTo()) blend(x, y, glm::dvec3(0.8, 0.79, 0.75), 0.9);
            }
    }
    // Major routes are drawn over the preview as crisp vectors. Avoid
    // the coarse raster's minimum stroke width bleeding across the map.
    if (detail==MapDetail::Preview && texel>4.) return out;
    const auto stroke = [&](glm::dvec2 a, glm::dvec2 b, double radius, const auto& colourAt) {
        const glm::dvec2 extent(half + (radius + 1.0) * texel);
        if (glm::any(glm::greaterThan(glm::min(a, b), origin + extent)) ||
            glm::any(glm::lessThan(glm::max(a, b), origin - extent))) return;
        const double len = glm::length(b - a);
        const int r = int(std::ceil(radius));
        for (double t = 0.0; t <= len; t += texel * 0.5) {
            const glm::dvec2 w = a + (b - a) * (len > 0.0 ? t / len : 0.0), q = mapPixel(w, size);
            const glm::dvec3 c = colourAt(w);
            for (int dy = -r; dy <= r; ++dy)
                for (int dx = -r; dx <= r; ++dx) {
                    const glm::ivec2 k(glm::floor(q) + glm::dvec2(dx, dy));
                    if (glm::length(glm::dvec2(k) + 0.5 - q) <= radius + 0.5) blend(k.x, k.y, c, 1.0);
                }
        }
    };
                                                                                
                                                                                


    if (texel<=40.) for (const auto& r:plan.island().watershed().reaches()) {
        if (r.kind!=terrain::Watercourse::Stream) continue;
        const double width=.5*(r.from.halfWidth+r.to.halfWidth);
        stroke(r.from.position,r.to.position,std::max(.23,width/texel),
               [](glm::dvec2) { return glm::dvec3(.19,.53,.69); });
    }
    const auto garden=[&](glm::dvec2 a,glm::dvec2 b) {
        const esplanade::Block block(a,b);
        if (!block.active()) return;
        const auto start=glm::min(a,b)-esplanade::verge,finish=glm::max(a,b)+esplanade::verge;
        if (!visible(start,finish)) return;
        const glm::ivec2 lo(glm::clamp(glm::floor(mapPixel(start,size)),0.,double(size)));
        const glm::ivec2 hi(glm::clamp(glm::ceil(mapPixel(finish,size)),0.,double(size)));
        for (int y=lo.y;y<hi.y;++y) for (int x=lo.x;x<hi.x;++x)
            if (!block.paved(mapWorld({x+.5,y+.5},size))) blend(x,y,{.32,.62,.34},1.);
    };
    const glm::dvec3 gravel(0.94, 0.72, 0.44);
    if (texel <= 72.0 && half <= 8500.0) {
        const auto low = origin - half - 2.0 * texel, high = origin + half + 2.0 * texel;
        const auto local = texel <= 12.0 ? plan.roadsNear(low, high) : plan.countryRoads(low, high);
        for (const auto& ref : local.roads) {
            if (ref.seedId < plan.roads().roads.size()) continue;
            const auto& road = *ref.road;
            if (road.kind == RoadKind::Highway || (road.deadEnd && texel > 24.0)) continue;
            const auto colour = road.dirt ? gravel : glm::dvec3(0.89, 0.87, 0.80);
            const double radius = std::max(road.dirt ? 0.26 : 0.36, road.width * 0.5 / texel);
            const bool avenue=texel<6. && esplanade::divided(road);
            for (std::size_t k = 1; k < road.pts.size(); ++k) {
                stroke(road.pts[k - 1], road.pts[k], radius, [&](glm::dvec2) { return colour; });
                if (avenue) garden(road.pts[k-1],road.pts[k]);
            }
        }
        if (texel <= 12.0)
            for (const auto& track : plan.tracks()) {
                if (!visible(track.lo, track.hi)) continue;
                const auto colour=dirtTrack(plan,track) ? gravel : glm::dvec3(.89,.87,.80);
                for (std::size_t k = 1; k < track.pts.size(); ++k) {
                    const auto a = track.pts[k - 1], b = track.pts[k];
                    if (!plan.metro().tile(layoutAt((a + b) * .5)))
                        stroke(a, b, 0.28, [&](glm::dvec2) { return colour; });
                }
            }
    }
    const auto& roads = plan.roads();
    for (int rank = 0; rank < 2; ++rank)
        for (std::size_t i = 0; i < roads.roads.size(); ++i) {
            const Road& road = roads.roads[i];
            if (road.highwayRoute() || (texel > 256.0 && !road.continental)) continue;
            const bool street = road.kind == RoadKind::Street || road.kind == RoadKind::Collector;
            if ((street ? 0 : 1) != rank || (street && texel > 256.0)) continue;
            if (i < roads.bounds.size()) {
                const auto& box = roads.bounds[i];
                if (!visible(box.lo - 2.0 * texel, box.hi + 2.0 * texel)) continue;
            }
            const double radius = std::max(0.5, road.width * 0.5 / texel) + (street || texel > 256.0 ? 0.0 : 0.5);
            const glm::dvec3 c = mountainRoad(road) ? glm::dvec3(.79,.56,1.) : road.dirt ? gravel : texel > 256.0 ? glm::dvec3(0.79, 0.76, 0.65)
                                               : street ? glm::dvec3(0.86, 0.85, 0.82) : glm::dvec3(0.98);
            const bool avenue=texel<6. && esplanade::divided(road);
            for (std::size_t i = 1; i < road.pts.size(); ++i) {
                stroke(road.pts[i - 1], road.pts[i], radius, [&](glm::dvec2) { return c; });
                if (avenue) garden(road.pts[i-1],road.pts[i]);
            }
        }
    if (texel <= 256.0) {
        for (const auto& [key, district] : plan.metro().districts()) {
            const auto cell = layoutCentre(district.cell);
            if (glm::any(glm::greaterThan(glm::abs(cell - origin), glm::dvec2(half + kLayoutSize)))) continue;
            for (const auto& seam : metroSeams(plan, district.cell))
                stroke(seam.pts.front(), seam.pts.back(), .25,
                       [](glm::dvec2) { return glm::dvec3(.69, .72, .68); });
        }
    }
    for (const MetroRoad& road : plan.metro().roads()) {
        const bool arterial = road.kind == MetroRoadKind::Arterial;
        stroke(road.a, road.b, arterial ? 0.4 : 1.15,
               [&](glm::dvec2) { return arterial ? glm::dvec3(0.82, 0.80, 0.72) : glm::dvec3(.94, .22, .18); });
    }
                                                                                        
    for (const auto& line:plan.localRail().lines) {
        if (!visible(line.lo-20.,line.hi+20.)) continue;
        const auto& route=line.route;
        const std::size_t stride=std::size_t(std::clamp(texel/route.step,1.,15.));
        const auto batch=128*stride;
        for (std::size_t k=0;k<route.pts.size();k+=batch) {
            const auto end=std::min(k+batch,route.pts.size());
            const double reach=(end-k)*route.step*1.1+24.;
            if (line.regional() && !visible(route.pts[k]-reach,route.pts[k]+reach)) continue;
            for (std::size_t i=k;i<end;i+=stride) {
                const auto next=(i+stride>=route.pts.size()?0:i+stride);
                const auto color=(i/(stride*4))%2?glm::dvec3(.78,.89,.92):glm::dvec3(.16,.27,.34);
                const auto tint=[&](glm::dvec2){return color;};
                stroke(route.pts[i],route.pts[next],std::max(.45,1.3/texel),tint);
                if (line.regional() && texel<4. && (line.mainOffset[i] || line.mainOffset[next])) {
                    const auto track=[&](std::size_t j) {
                        return route.pts[j]+route.normalAt(j)*double(line.mainOffset[j]);
                    };
                    stroke(track(i),track(next),std::max(.45,1.3/texel),tint);
                }
            }
        }
        if (line.regional() && texel<6.) for (std::size_t k=0;k<route.stations.size();++k) {
            const auto& walk=plan.localRail().stations[line.firstStation+k].walk;
            stroke(walk.from,walk.to,std::max(.4,1.5/texel),[](glm::dvec2){return glm::dvec3(.85,.85,.77);});
        }
        for (const auto& st:route.stations) {
            const auto p=route.at(st.s), delta=route.dir(st.s)*36.;
            stroke(p-delta,p+delta,std::max(1.48,5./texel),[](glm::dvec2){return glm::dvec3(.08,.14,.21);});
        }
    }
    const Railway& rail = plan.railway();
    for (std::size_t i = 0; i < rail.pts.size(); ++i) {
        const glm::dvec3 c = rail.tunnel[i] ? glm::dvec3(0.55) : (i / 4) % 2 ? glm::dvec3(0.97) : glm::dvec3(0.25);
        stroke(rail.pts[i], rail.pts[rail.next(i)], std::max(0.7, 3.0 / texel), [&](glm::dvec2) { return c; });
    }
    for (const RailStation& st : rail.stations) {
        const glm::dvec2 p = rail.at(st.s);
        stroke(p - rail.dir(st.s) * kPlatform * 0.5, p + rail.dir(st.s) * kPlatform * 0.5, std::max(1.5, 9.0 / texel),
               [&](glm::dvec2) { return glm::dvec3(0.2); });
    }
    return out;
}

std::vector<VillageMarker> villageMarkers(const Plan& plan, glm::dvec2 lo, glm::dvec2 hi) {
    std::vector<VillageMarker> marks;
    const auto first = layoutAt(lo), last = layoutAt(hi);
    for (int z = first.y; z <= last.y; ++z)
        for (int x = first.x; x <= last.x; ++x) {
            const auto tile = plan.countryVillage({x, z});
            if (!tile) continue;
            const auto p = tile->hoods.front().centre;
            if (glm::any(glm::lessThan(p, lo)) || glm::any(glm::greaterThanEqual(p, hi))) continue;
            const auto lots = tile->plots.size();
            marks.push_back({p, lots < 15 ? 2.0f : lots < 32 ? 2.7f : 3.5f});
        }
    return marks;
}

std::vector<MapLine> mapHighways(const Plan& plan) {
    std::vector<MapLine> out;
    const std::vector<Road>& roads = plan.roads().roads;
    for (std::size_t ri = 0; ri < roads.size(); ++ri) {
        const Road& r = roads[ri];
        if (!r.highwayRoute() && r.kind!=RoadKind::Ring) continue;
        std::vector<const Viaduct*> decks;
        for (const Viaduct& v : plan.roads().viaducts)
            if (v.road == ri) decks.push_back(&v);
        double s = 0.0;
        for (std::size_t i = 1; i < r.pts.size(); ++i) {
            const double len = glm::length(r.pts[i] - r.pts[i - 1]);
            const bool bridge = std::any_of(decks.begin(), decks.end(), [&](const auto* v) { return v->over(s + len * 0.5); });
            out.push_back({r.pts[i - 1], r.pts[i], r.width, bridge, r.crosstown || r.kind==RoadKind::Ring});
            s += len;
        }
    }
    for (const auto& road : plan.metro().roads())
        if (road.kind != MetroRoadKind::Arterial)
            out.push_back({road.a,road.b,kHighwayWidth,false,true});
    return out;
}

}                   

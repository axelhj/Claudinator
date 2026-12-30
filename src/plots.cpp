#include "plots.hpp"
#include "boulevards.hpp"
#include "public_sites.hpp"
#include "layout.hpp"
#include "rng.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_map>
namespace town {
namespace {
constexpr double kBucket = 64.0;                                        
constexpr double kVerge = 2.0;                                                   

                                                                                                
                                                                                        
struct Frontage {
    double w0, w1, d0, d1;
    float touch;
    double gap0, gap1;
    float empty;
};
constexpr Frontage kFrontage[4] = {{18.0, 34.0, 20.0, 34.0, 0.8f, 1.0, 4.0, 0.05f},
                                   {35.0, 70.0, 35.0, 58.0, 0.2f, 4.0, 16.0, 0.15f},
                                   {16.0, 30.0, 26.0, 42.0, 0.45f, 2.0, 12.0, 0.14f},
                                   {45.0, 85.0, 45.0, 75.0, 0.1f, 6.0, 20.0, 0.2f}};
constexpr Frontage kAvenue{18.,31.,23.,35.,.32f,.85,3.8,.04f};
constexpr Frontage kOldTown{10.5,16.,13.,21.,.95f,.4,1.2,.015f};
constexpr Frontage kSubdivision{15.5,23.,25.,34.,.57f,.8,2.4,.05f};
// Include broad plots for walled courtyards among the narrow village houses.
constexpr Frontage kDesertVillage{11.8, 26.5, 21., 34., .79f, .65, 2.4, .035f};
constexpr Frontage kCottage{12.2, 19.5, 19., 31., .65f, 1., 4., .045f};
constexpr Frontage kDense{11.0, 15.0, 22.0, 27.0, 0.75f, 1.0, 2.5, 0.04f};                         
constexpr double kParkMin = 55.0, kParkMax = 90.0;                                

std::uint64_t key(glm::dvec2 p) {
    const auto i = std::int32_t(std::floor(p.x / kBucket)), j = std::int32_t(std::floor(p.y / kBucket));
    return grid::pack(i, j);
}

                                                        
template <typename Map>
void addBox(Map& m, glm::dvec2 lo, glm::dvec2 hi, std::uint32_t item) {
    for (double y = std::floor(lo.y / kBucket) * kBucket; y <= hi.y; y += kBucket)
        for (double x = std::floor(lo.x / kBucket) * kBucket; x <= hi.x; x += kBucket)
            m[key({x + 1.0, y + 1.0})].push_back(item);
}

                                                                          
bool overlap(const Plot& a, const Plot& b, double margin) {
    const glm::dvec2 axes[4] = {a.right(), a.front, b.right(), b.front};
    const glm::dvec2 ha = a.size * 0.5 + kPlotGap + margin, hb = b.size * 0.5 + kPlotGap + margin;
    for (const glm::dvec2 ax : axes) {
        const double ra = ha.x * std::abs(glm::dot(a.right(), ax)) + ha.y * std::abs(glm::dot(a.front, ax));
        const double rb = hb.x * std::abs(glm::dot(b.right(), ax)) + hb.y * std::abs(glm::dot(b.front, ax));
        if (std::abs(glm::dot(b.centre - a.centre, ax)) >= ra + rb) return false;
    }
    return true;
}

struct Builder {
    const terrain::Island& island;
    const std::vector<Neighbourhood>& hoods;
    const RoadNet& net;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> segs, plots;
    std::vector<std::pair<std::size_t, std::size_t>> segList;                        
    std::vector<Plot> out;

    Builder(const terrain::Island& i, const std::vector<Neighbourhood>& h, const RoadNet& n)
        : island(i), hoods(h), net(n) {
        for (std::size_t r = 0; r < net.roads.size(); ++r)
            for (std::size_t k = 1; k < net.roads[r].pts.size(); ++k) {
                const glm::dvec2 a = net.roads[r].pts[k - 1], b = net.roads[r].pts[k];
                const double pad = net.roads[r].halfCorridor() + 12.0;
                addBox(segs, glm::min(a, b) - pad, glm::max(a, b) + pad, std::uint32_t(segList.size()));
                segList.push_back({r, k - 1});
            }
    }

                                                                            
    bool clearOfRoads(glm::dvec2 p, double margin) const {
        const auto it = segs.find(key(p));
        if (it == segs.end()) return true;
        for (const std::uint32_t s : it->second) {
            const Road& r = net.roads[segList[s].first];
            const glm::dvec2 a = r.pts[segList[s].second], b = r.pts[segList[s].second + 1];
            double need = r.halfCorridor() + margin;
            if (r.hood < 0) need += kVerge;
            if (segmentDistance(p, a, b) < need) return false;
            if (r.deadEnd && segList[s].second + 2 == r.pts.size() &&
                glm::length(p - b) < r.width * 0.5 + 3.5 + r.sidewalk + margin)
                return false;
        }
        return true;
    }

    bool fits(const Plot& p,bool boulevard=false) const {
        const double hx = p.size.x * 0.5 + kPlotGap, hy = p.size.y * 0.5 + kPlotGap;
        const double radius = std::hypot(hx, hy);
        const glm::ivec2 lo(glm::floor((p.centre - radius) / kBucket)), hi(glm::floor((p.centre + radius) / kBucket));
        const auto local = [&](glm::dvec2 q) {
            return glm::dvec2(glm::dot(q - p.centre, p.right()), glm::dot(q - p.centre, p.front));
        };
        for (int z = lo.y; z <= hi.y; ++z)
            for (int x = lo.x; x <= hi.x; ++x) {
                const auto it = segs.find(grid::pack(x, z));
                if (it == segs.end()) continue;
                for (const auto s : it->second) {
                    const auto [id, k] = segList[s];
                    const auto& road = net.roads[id];
                    auto a = local(road.pts[k]), b = local(road.pts[k + 1]);
                    const auto bound = p.size * .5 + kPlotGap + road.halfCorridor() + .25;
                    if (cropLine(a, b, -bound, bound)) return false;
                }
            }
        for (int k = 0; k < 4; ++k) {
            const auto it = plots.find(key(p.corner(k)));
            if (it == plots.end()) continue;
            for (const std::uint32_t o : it->second)
                if (overlap(p,out[o],(hoods[p.hood].oldTown || (p.rowFloors && out[o].rowFloors)) && p.hood==out[o].hood
                    ? (!hoods[p.hood].mediterranean && glm::dot(p.front,out[o].front) > .999999
                       ? -kPlotGap - 1e-6 : -.19) : .3)) return false;
        }
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                const glm::dvec2 q = p.centre + p.right() * (hx * i) + p.front * (hy * j);
                if (!clearOfRoads(q, 0.3)) return false;
                if (boulevard) {
                    if (boulevardOwner(hoods,q)<0 || island.shore(q)<kBeachBelt+kGreenbelt) return false;
                } else if (const auto r=hoodAt(island,hoods,q);
                           r.green || (r.hood!=p.hood && (r.hood<0 || !hoods[p.hood].sharesGrid(hoods[r.hood])))) return false;
                if (island.reservesWater(q,14.)) return false;
                if (!island.planetary() && p.hood == 0 && glm::length(q - grid::kTownCentre) < kPlazaClear) return false;
            }
        return true;
    }

    bool broadSite(const Plot& p) const {
        if (!fits(p) || !roomy(p)) return false;
        const double r=glm::length(p.size)*.5+2.;
        const glm::ivec2 lo(glm::floor((p.centre-r)/kBucket)), hi(glm::floor((p.centre+r)/kBucket));
        for (int j=lo.y; j<=hi.y; ++j) for (int i=lo.x; i<=hi.x; ++i) {
            const auto bucket=plots.find(grid::pack(i,j));
            if (bucket==plots.end()) continue;
            for (auto id : bucket->second) if (overlap(p,out[id],.3)) return false;
        }
        double low=1e9, high=-1e9;
        for (int k=0; k<=4; ++k) {
            const auto q=k==4 ? p.centre : p.corner(k);
            const double h=island.ground(q);
            low=std::min(low,h);
            high=std::max(high,h);
        }
        return low>2. && high-low<4.;
    }

    void add(const Plot& p) {
        const double r = glm::length(p.size) * 0.5 + kPlotGap + 1.0;
        addBox(plots, p.centre - r, p.centre + r, std::uint32_t(out.size()));
        out.push_back(p);
    }

                                                                                               
                                                                            
    bool roomy(const Plot& p) const {
        const glm::ivec2 n(glm::ceil(p.size / 10.0));
        for (int j = 0; j <= n.y; ++j)
            for (int i = 0; i <= n.x; ++i) {
                const glm::dvec2 f = glm::dvec2(i, j) / glm::dvec2(n) - 0.5;
                if (!clearOfRoads(p.centre + p.right() * (f.x * p.size.x) + p.front * (f.y * p.size.y), 0.3)) return false;
            }
        return true;
    }

                                                                                              
                                                             
    void square(const SquareSite& site) {
        const Neighbourhood& nb = hoods[std::size_t(site.hood)];
        const grid::Zone zone = nb.inCentre(site.centre, kCentreFringe) ? grid::Zone::Downtown : nb.zone;
        Plot sq;
        sq.front = site.front;
        sq.hood = site.hood;
        sq.zone = zone;
        sq.square = true;
        sq.seed = rng::hash(island.seed(), 0x590B, site.hood);
        sq.size = site.size - 2.0 * kPlotGap;
        sq.centre = site.centre;
        // Preserve the civic square in a sloping city block by
        // retreating from its edges. Never force it across roads or water.
        if (island.planetary() && nb.zone==grid::Zone::Downtown) {
            while (glm::min(sq.size.x,sq.size.y)>25. && (!fits(sq) || !roomy(sq))) sq.size-=3.;
        }
        if (!fits(sq) || !roomy(sq)) return;
        add(sq);
        Plot civic = sq;
        civic.square = false;
        civic.civic = true;
        civic.seed = rng::hash(island.seed(), 0xC1C1, site.hood);
        civic.size = site.civicSize - 2.0 * kPlotGap;
        civic.centre = site.civic;
        if (fits(civic) && roomy(civic)) add(civic);
    }

                                                                                          
                                                                                        
                                                                                            
    void oldTownRow(const Road& road,std::size_t ri,double side) {
        Rng r(rng::hash(island.seed(),0xCAB0,ri,side>0.));
        for (std::size_t i=1;i<road.pts.size();++i) {
            const auto start=road.pts[i-1], delta=road.pts[i]-start;
            const double length=glm::length(delta), usable=length-12.;
            if (usable<10.) continue;
            const auto along=delta/length;
            const int count=std::max(1,int(std::round(usable/r.uniform(11.5f,15.f))));
            double offset=6.;
            for (int j=0;j<count;++j) {
                const double end=6.+usable*(j+1)/count+(j+1==count ? 0. : r.uniform(-.7f,.7f));
                const auto centre=start+along*((offset+end)*.5);
                Plot p;
                p.hood=road.hood;
                p.zone=grid::Zone::Downtown;
                p.seed=rng::hash(island.seed(),0xC057,int(centre.x),int(centre.y),j,side>0.);
                p.front=side*glm::dvec2(along.y,-along.x);
                p.verge=.9f;
                p.size.x=end-offset-(hoods[p.hood].mediterranean ? .68 : 0.);
                for (double depth : {double(r.uniform(14.f,19.f)),11.5,9.5}) {
                    p.size.y=depth;
                    p.centre=centre-p.front*(road.halfCorridor()+p.verge+depth*.5);
                    if (fits(p)) { add(p); break; }
                }
                offset=end;
            }
        }
    }

    void line(std::size_t ri, double s) {
        const Road& road = net.roads[ri];
        if (road.hood>0 && hoods[road.hood].oldTown) return oldTownRow(road,ri,s);
        const bool main = road.hood < 0;
        const double setback = road.halfCorridor() + (main ? kVerge : 0.0) + 0.4;
        const auto hoodOf = [&](glm::dvec2 p) { return main ? hoodAt(island, hoods, p).hood : road.hood; };
        std::vector<double> arc{0.0};
        for (std::size_t k = 1; k < road.pts.size(); ++k)
            arc.push_back(arc.back() + glm::length(road.pts[k] - road.pts[k - 1]));
        const auto at = [&](double t, glm::dvec2& dir) {
            std::size_t k = 1;
            while (k + 1 < road.pts.size() && arc[k] < t) ++k;
            dir = glm::normalize(road.pts[k] - road.pts[k - 1]);
            return glm::mix(road.pts[k - 1], road.pts[k], std::clamp((t - arc[k - 1]) / (arc[k] - arc[k - 1]), 0.0, 1.0));
        };
        Rng r(rng::hash(island.seed(), 0x9107, ri, s > 0.0));
        double t = r.uniform(0.0f, 6.0f);
        bool touching = false;                                    
        for (int n = 0; t < arc.back(); ++n) {
            glm::dvec2 dir;
            const glm::dvec2 here = at(t, dir);
                                                                                        
            const int hood = hoodOf(here + glm::dvec2(-dir.y, dir.x) * (s * (setback + 20.0)));
            if (hood < 0) {
                t += 8.0, touching = false;
                continue;
            }
            const auto zoneOf = [&](int h, glm::dvec2 at) {                                          
                const Neighbourhood& nb = hoods[std::size_t(h)];
                return nb.inCentre(at, kCentreFringe) ? grid::Zone::Downtown : nb.zone;
            };
            const grid::Zone zone = zoneOf(hood, here);
            const bool dense = hoods[std::size_t(hood)].dense && zone == grid::Zone::Residential;
            const bool cottage = hoods[std::size_t(hood)].village && zone == grid::Zone::Residential;
            const auto& nb = hoods[std::size_t(hood)];
            const bool subdivision = nb.suburb && nb.density>1.f && zone==grid::Zone::Residential;
            const Frontage& f = cottage && island.desert() ? kDesertVillage :
                                nb.oldTown ? kOldTown : nb.avenue ? kAvenue : cottage ? kCottage : dense ? kDense : subdivision ? kSubdivision : kFrontage[std::size_t(zone)];
            if (r.chance(f.empty)) {
                t += r.uniform(float(f.w0), float(f.w1)), touching = false;
                continue;
            }
            const double w = r.uniform(float(f.w0), float(f.w1)), depth = r.uniform(float(f.d0), float(f.d1));
            if (t + w > arc.back()) break;
            auto seed = rng::hash(island.seed(),0x9108,ri,s>0.,n);
            if (subdivision || nb.mediterranean || island.desert()) seed=rng::hash(seed,int(here.x),int(here.y));
            Rng sites(rng::hash(seed,0xF107));
            const bool home=zone==grid::Zone::Residential;
            const bool centre=zone==grid::Zone::Downtown;
            const bool office=zone==grid::Zone::Office;
            const bool available = !nb.oldTown && !dense && !cottage && !touching;
            const bool standard = available && sites.chance(nb.avenue ? .065f : home ? .11f : centre ? .26f : .22f);
            Rng grounds(rng::hash(seed,0xC4571E,int(here.x),int(here.y)));
            const bool grand = available && home && !standard && grounds.chance(.08f);
            if (standard || grand) {
                const double width=grand ? grounds.uniform(87,101) : home ? sites.uniform(35,47) : centre ? sites.uniform(43,77) :
                                   office ? sites.uniform(67,94) : sites.uniform(80,109);
                const double reach=grand ? grounds.uniform(67,83) : home ? sites.uniform(35,49) : centre ? sites.uniform(37,61) :
                                   office ? sites.uniform(47,67) : sites.uniform(54,80);
                if (t+width<=arc.back()) {
                    const auto mid=at(t+.5*width,dir);
                    Plot large;
                    large.front=glm::dvec2(dir.y,-dir.x)*s;
                    large.hood=hood;
                    large.zone=zone;
                    large.verge=float(setback-road.halfCorridor()+kPlotGap);
                    large.seed=seed;
                    large.size=glm::dvec2(width,reach)-2.*kPlotGap;
                    large.centre=mid-large.front*(setback+.5*reach);
                    if (zoneOf(hood,mid)==zone && broadSite(large)) {
                        add(large);
                        t+=width+sites.uniform(1.f,4.f);
                        touching=false;
                        continue;
                    }
                }
            }
            const glm::dvec2 mid = at(t + w * 0.5, dir), left(-dir.y, dir.x);
            Plot p;
            p.front = -left * s;
            p.verge = float(setback - road.halfCorridor() + kPlotGap);
            p.hood = hoodOf(mid + left * (s * (setback + depth * 0.5)));
            if (p.hood != hood) {
                t += 4.0, touching = false;
                continue;
            }
            p.zone = zoneOf(p.hood, mid);
            p.tight = dense && !main && p.zone == grid::Zone::Residential;
            p.seed = seed;
            p.shared = touching ? (s > 0.0 ? Plot::kSharedRight : Plot::kSharedLeft) : 0;
            bool placed = false;
            for (const double d : {depth, depth * 0.7}) {
                p.size = glm::dvec2(w, d) - 2.0 * kPlotGap;
                p.centre = mid + left * (s * (setback + d * 0.5));
                if (fits(p)) {
                    add(p);
                    placed = true;
                    break;
                }
            }
            if (!placed) {
                t += 4.0, touching = false;
                continue;
            }
            touching = r.chance(f.touch);
            t += w + (touching ? 0.0 : r.uniform(float(f.gap0), float(f.gap1)));
        }
    }
};

}              

std::vector<Plot> buildPlots(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                             const RoadNet& roads, bool metro) {
    Builder b(island, hoods, roads);
    reservePublicSites(b);
    for (const SquareSite& site : roads.squares) b.square(site);
    infillStreets(b,FrontagePass::Row);
                                                                           
    for (std::size_t i = 0; i < roads.roads.size(); ++i)
        if (i == 0 || roads.roads[i].hood >= 0 || (metro && roads.roads[i].kind == RoadKind::Collector))
            for (const double s : {1.0, -1.0}) b.line(i, s);
    infillStreets(b);
    if (metro) infillBoulevards(b);
    std::vector<Plot>& out = b.out;
    for (std::size_t h = 1; h < hoods.size(); ++h) {
        const Neighbourhood& nb = hoods[h];
        if ((nb.zone != grid::Zone::Residential && nb.zone != grid::Zone::Office) || nb.suburb) continue;
        const auto sq = std::find_if(out.begin(), out.end(), [&](const Plot& p) { return p.square && p.hood == int(h); });
        std::size_t nearest = out.size(), furthest = out.size();
        double bn = 1e18, bf = -1.0;
        for (std::size_t i = 0; i < out.size(); ++i) {
            const Plot& p = out[i];
            if (p.hood != int(h) || p.site!=PublicSite::None || p.square || p.civic || p.zone != nb.zone || p.size.x < 20.0 || p.size.y < 28.0) continue;
            if (sq != out.end()) {
                if (const double d = glm::length(p.centre - sq->centre); d < bn) bn = d, nearest = i;
            }
            if (const double d = glm::length(p.centre - nb.centre); d > bf) bf = d, furthest = i;
        }
        if (nearest < out.size()) out[nearest].flex = true;
        if (furthest < out.size() && rng::hash(island.seed(), 0xF1E7, h) % 2 == 0) out[furthest].flex = true;
    }
                                                                                            
                                                        
    for (std::size_t h = 0; h < hoods.size(); ++h) {
        const Neighbourhood& nb = hoods[h];
        if (nb.zone != grid::Zone::Downtown && !metro) continue;
        if (nb.oldTown && h%3) continue;
        for (int k = 0; k < (h == 0 || nb.zone != grid::Zone::Downtown ? 1 : 2); ++k) {
            Rng r(rng::hash(island.seed(), 0x9A4D, h, k));
            const double a = r.uniform(0.0f, 6.2831853f);
            const double d = h == 0 ? r.uniform(260.0f, 420.0f) : r.uniform(0.15f, 0.6f) * (nb.centreReach > 0.0 ? nb.centreReach : nb.reach);
            const glm::dvec2 c = nb.centre + d * glm::dvec2(std::cos(a), std::sin(a));
            const double radius = r.uniform(float(kParkMin), float(kParkMax));
            for (Plot& p : out)
                if (p.site==PublicSite::None && p.hood == int(h) && (p.zone == grid::Zone::Downtown || metro) && !p.civic && !p.flex && !p.square &&
                    glm::length(p.centre - c) < radius)
                    p.park = true;
        }
    }
    return std::move(b.out);
}

}                   

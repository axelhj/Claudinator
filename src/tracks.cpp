#include "tracks.hpp"
#include "province_survey.hpp"
#include "farm_water.hpp"
#include "plan.hpp"
#include "district_junctions.hpp"
#include "planning_batch.hpp"
#include "hood_lookup.hpp"
#include "road_runs.hpp"
#include "site_clearance.hpp"
#include "seafront.hpp"
#include "survey.hpp"
#include "rng.hpp"
#include <numbers>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace town {
namespace {



                                                                                            
                                                                                  
std::vector<glm::dvec2> nearestRoads(const RoadNet& net, const RoadRuns& runs, glm::dvec2 p) {
    std::vector<glm::dvec2> out, main, alternate;
                                                                                          
                                                                                      
    std::vector<std::pair<double, std::size_t>> order;
    // A crossing trunk with no segment inside the search square can
    // never produce a gate. Rank the survivors in the original order.
    runs.visit(p-3.*kFarmReach,p+3.*kFarmReach,[&](RoadRuns::Run run) {
        const auto i=run.road;
        const RoadNet::Box b = i < net.bounds.size() ? net.bounds[i] : RoadNet::Box{glm::dvec2(-1e18), glm::dvec2(1e18)};
        const double bound = glm::length(glm::max(glm::max(b.lo - p, p - b.hi), 0.0));
        if (!net.roads[i].slip && bound <= 3.0 * kFarmReach) order.push_back({bound, i});
    });
    std::sort(order.begin(), order.end());
    order.erase(std::unique(order.begin(),order.end()),order.end());
    std::vector<double> found;                                                                
    for (const auto& [bound, i] : order) {
        if (found.size() >= 12 && bound > found.front()) break;
        const Road& r = net.roads[i];
        double best = std::numeric_limits<double>::max();
        glm::dvec2 at{0.0};
        int segment=0;
        for (std::size_t k = 1; k < r.pts.size(); ++k) {
            const glm::dvec2 x = closestOnSegment(p, r.pts[k - 1], r.pts[k]);
            if (glm::length(x - p) < best) best = glm::length(x - p), at = x, segment=int(k);
        }
        if (r.pts.size()<2 || !atGrade(net,i,at)) continue;
        (r.hood < 0 ? main : out).push_back(at);
        if (best<=kFarmReach && r.hood<0) for (int step:{-1,1}) {
            auto from=at;
            int k=step>0 ? segment : segment-1;
            double distance=0.;
            for (double offset:{105.,245.,430.}) {
                while (k>=0 && k<int(r.pts.size())) {
                    const auto to=r.pts[k];
                    const double len=glm::distance(from,to);
                    if (len>0. && distance+len>=offset) {
                        const auto q=glm::mix(from,to,(offset-distance)/len);
                        if (atGrade(net,i,q)) alternate.push_back(q);
                        break;
                    }
                    distance+=len;
                    from=to;
                    k+=step;
                }
            }
        }
        if (r.hood >= 0) {
            found.push_back(best), std::push_heap(found.begin(), found.end());
            if (found.size() > 12) std::pop_heap(found.begin(), found.end()), found.pop_back();
        }
    }
    const auto nearer = [&](glm::dvec2 a, glm::dvec2 b) { return glm::length(a - p) < glm::length(b - p); };
    std::sort(out.begin(), out.end(), nearer);
    if (out.size() > 12) out.resize(12);
    for (const glm::dvec2 m : main)
        if (glm::length(m - p) < 3.0 * kFarmReach) out.push_back(m);
    std::sort(out.begin(), out.end(), nearer);
    if (out.size()>12) out.resize(12);
    std::sort(alternate.begin(),alternate.end(),nearer);
    out.insert(out.end(),alternate.begin(),alternate.end());
    return out;
}

                                                                                           
                                                  
std::vector<glm::dvec2> route(const Farm& f, glm::dvec2 t, bool direct) {
    const glm::dvec2 l = f.local(t);
    const double eb0 = l.y > 0.5 ? 1.0 : 0.0, ea = std::round(l.x), eb = std::round(l.y);
    std::vector<glm::dvec2> local{{0.5, 0.5}, {0.5, eb0}, {ea, eb0}, {ea, eb}, {l.x, eb}, l};
    if (direct) local = {{0.5, 0.5}, {0.5, eb0}, l};
    std::vector<glm::dvec2> out;
    for (std::size_t i = 0; i < local.size(); ++i) {
        const glm::dvec2 w = f.pos(local[i].x, local[i].y);
        if (out.empty() || glm::length(w - out.back()) > 1.0) out.push_back(w);
        else if (i + 1 == local.size() && out.size() > 1) out.back() = w;                                
    }
    return out;
}

                                                                                
// Bow the long sides of field parcels. Keep the yard straight for the
// gates and leave a tangent for the ramp onto the public carriageway.
void curveFields(std::vector<glm::dvec2>& path, double sign, Rng random) {
    std::vector<glm::dvec2> line{path.front()};
    for (std::size_t i=1;i<path.size();++i) {
        const auto a=path[i-1], b=path[i];
        const double len=glm::distance(a,b);
        const double start=i==1 ? 26. : 0.;
        const double finish=i+1==path.size() ? 48. : 0.;
        const double run=len-start-finish;
        if (run>64.) {
            const auto dir=(b-a)/len, side=glm::dvec2(-dir.y,dir.x);
            const double arc=random.uniform(.048f,.094f);
            const double wave=random.uniform(240.f,425.f);
            const int n=std::max(5,int(std::ceil(run/18.)));
            if (start) line.push_back(a+dir*start);
            for (int j=1;j<n;++j) {
                const double t=double(j)/n;
                const double envelope=std::sin(std::numbers::pi*t);
                const double sweep=run<wave ? 1. : std::sin(2.*std::numbers::pi*t*run/wave);
                line.push_back(a+dir*(start+t*run)+side*(sign*std::min(wave*arc,run*arc)*envelope*envelope*sweep));
            }
            if (finish) line.push_back(b-dir*finish);
            sign=-sign;
        }
        line.push_back(b);
    }
    path=std::move(line);
}

bool endAtRoad(const RoadNet& net, const RoadRuns& runs, std::vector<glm::dvec2>& pts) {
    double walked = 0.0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const glm::dvec2 p = pts[i - 1], q = pts[i];
        double bestT = 2.0;
        std::size_t owner=0;
        const glm::dvec2 lo = glm::min(p, q), hi = glm::max(p, q);
        runs.visit(lo,hi,[&](RoadRuns::Run run) {
            const auto& road=net.roads[run.road];
            for (std::size_t k=run.first;k<run.end;++k) {
                const auto x=segmentCross(p,q,road.pts[k-1],road.pts[k]);
                if (x && (x->x<bestT || (x->x==bestT && run.road<owner)) &&
                    walked+x->x*glm::length(q-p)>10.) bestT=x->x,owner=run.road;
            }
        });
        walked += glm::length(q - p);
        if (bestT <= 1.0) {
            pts[i] = p + (q - p) * bestT;
            pts.resize(i + 1);
            return !net.roads[owner].slip && atGrade(net,owner,pts.back());
        }
    }
    return true;
}

                                                                                         
                            
bool clearOfRamps(const RoadNet& net, const Track& track) {
    for (auto i=net.roads.size(); i && net.roads[i-1].slip; --i) {
        const auto& road=net.roads[i-1];
        const double gap=road.halfCorridor()+kTrackHalf+2.;
        if (i<=net.bounds.size() && (glm::any(glm::lessThan(net.bounds[i-1].hi,track.lo-gap)) ||
                                    glm::any(glm::lessThan(track.hi+gap,net.bounds[i-1].lo)))) continue;
        for (std::size_t k=1;k<track.pts.size();++k) for (std::size_t j=1;j<road.pts.size();++j) {
            const auto a=track.pts[k-1], b=track.pts[k], p=road.pts[j-1], q=road.pts[j];
            if (segmentCross(a,b,p,q) || segmentDistance(a,p,q)<gap || segmentDistance(b,p,q)<gap ||
                segmentDistance(p,a,b)<gap || segmentDistance(q,a,b)<gap) return false;
        }
    }
    return true;
}

bool fits(const HoodLookup& coverage,const terrain::Island& island,const std::vector<glm::dvec2>& pts) {
    // Most rejected approaches cross a neighbourhood just before reaching
    // the public road. Check that end before sampling any terrain heights.
    std::vector<double> arc(pts.size());
    for (std::size_t i=1;i<pts.size();++i)
        arc[i]=arc[i-1]+glm::length(pts[i]-pts[i-1]);
    for (std::size_t i=pts.size()-1;i>0;--i) {
        const double len=glm::length(pts[i]-pts[i-1]);
        const int steps=int(std::ceil(len/10.));
        for (int j=steps;j>0;--j) {
            if (arc.back()-(arc[i-1]+len*j/steps)<=30.) continue;
            const auto p=glm::mix(pts[i-1],pts[i],double(j)/steps);
            if (coverage.owner(p,false)>=0) return false;
        }
    }
    double height=island.ground(pts.front());
    if (height<1.) return false;
    for (std::size_t i=1;i<pts.size();++i) {
        const double len=glm::length(pts[i]-pts[i-1]);
        const int steps=int(std::ceil(len/10.));
        for (int j=1;j<=steps;++j) {
            const auto p=glm::mix(pts[i-1],pts[i],double(j)/steps);
            const double next=island.ground(p);
            if (next<1. || std::abs(next-height)>.155*len/steps) return false;
            height=next;
        }
    }
    for (std::size_t i=1;i<pts.size();++i)
        if (!farmWater::lane(island,pts[i-1],pts[i],kTrackHalf)) return false;
    return true;
}

                                                                            
std::vector<glm::dvec2> rounded(const std::vector<glm::dvec2>& pts,double radius) {
    std::vector<glm::dvec2> out{pts.front()};
    for (std::size_t i = 1; i + 1 < pts.size(); ++i) {
        const glm::dvec2 a = pts[i] - pts[i - 1], b = pts[i + 1] - pts[i];
        const double la = glm::length(a), lb = glm::length(b);
        const double turn = std::acos(std::clamp(glm::dot(a / la, b / lb), -1.0, 1.0));
        const double cut = std::min({radius * std::tan(turn * 0.5), la * 0.45, lb * 0.45});
        if (turn < 0.05 || cut < 0.5) {
            out.push_back(pts[i]);
            continue;
        }
        const glm::dvec2 p0 = pts[i] - a / la * cut, p1 = pts[i] + b / lb * cut;
        const int steps=std::max(4,int(std::ceil(turn/.23)));
        for (int k = 0; k <= steps; ++k) {
            const double t = double(k) / steps;
            out.push_back((1 - t) * (1 - t) * p0 + 2 * t * (1 - t) * pts[i] + t * t * p1);
        }
    }
    out.push_back(pts.back());
    return out;
}

}              

static bool farmSite(const terrain::Island& island,const std::vector<Neighbourhood>& hoods,
                     const RoadNet& roads,const Farm& f,const RoadRuns* runs) {
    bool access=false,clear=true;
    const auto test=[&](RoadRuns::Run run) {
        const Road& road=roads.roads[run.road];
        if (!clear || (access && road.hood>=0)) return;
        for (std::size_t k=run.first;k<run.end;++k) {
            const double d=segmentDistance(f.site,road.pts[k-1],road.pts[k]);
            if (d<kFarmReach) access=true;
            if (road.hood<0 && d<40.) { clear=false; return; }
        }
    };
    if (runs) runs->visit(f.site-kFarmReach,f.site+kFarmReach,test);
    else for (std::size_t i=0;i<roads.roads.size();++i)
        if (roads.near(i,f.site,kFarmReach)) test({i,1,roads.roads[i].pts.size()});
    if (!clear || !access) return false;
    for (const RoadNet::Box& b:roads.towns) {
        if (b.empty() || !glm::all(glm::greaterThanEqual(f.site,b.lo-kFarmReach)) ||
            !glm::all(glm::lessThanEqual(f.site,b.hi+kFarmReach))) continue;
        const Region r=regionAt(island,hoods,f.site);
        return r.hood<0 && !r.green && farmWater::yard(island,f);
    }
    return false;
}

bool hasFarmstead(const terrain::Island& island,const std::vector<Neighbourhood>& hoods,
                  const RoadNet& roads,const Farm& f) {
    return farmSite(island,hoods,roads,f,nullptr);
}

std::vector<Track> buildTracks(const Plan& plan,const Survey* survey) {
    if (survey && survey->cancelled()) return {};
    auto island=plan.island();
    island.setRoadCuts(roadCuts(plan.roads(),island));
    const auto& hoods=plan.hoods();
    const auto& roads=plan.roads();
    // Coastal parking is reserved before farm drives. Reject a crossing
    // of the footprint even when both ends of a long farm lane lie outside.
    std::vector<glm::dvec2> parking;
    const auto& walks=plan.waterfronts();
    for (unsigned id=0;id<walks.size();++id)
        if (const auto* walk=walks.ocean(id);walk && !walk->boulevard())
            parking.push_back(walk->ring[walk->ring.size()/2].edge(kBeachStopOffset));
    const SiteClearance reserved(plan.airfields(),plan.harbours(),40.);
    const auto blocked=[&](glm::dvec2 p) {
        return reserved.blocked(p,40.,30.) || plan.nearRail(p,25.);
    };
    std::vector<Track> out;


    std::unordered_set<std::uint64_t> candidates;
    for (const Road& road : roads.roads)
        for (std::size_t k = 1; k < road.pts.size(); ++k) {
            const auto a = road.pts[k - 1], b = road.pts[k];
            const glm::ivec2 lo(glm::floor((glm::min(a, b) - kFarmReach) / kFarmPitch));
            const glm::ivec2 hi(glm::floor((glm::max(a, b) + kFarmReach) / kFarmPitch));
            for (int j = lo.y; j <= hi.y; ++j)
                for (int i = lo.x; i <= hi.x; ++i) candidates.insert(grid::pack(i, j));
        }
    std::vector<glm::ivec2> sites;
    for (const RoadNet::Box& box : roads.towns) {
        if (box.empty()) continue;
        const glm::ivec2 lo(glm::floor((box.lo - kFarmReach) / kFarmPitch) - 1.0), hi(glm::ceil((box.hi + kFarmReach) / kFarmPitch) + 1.0);
        for (int j = lo.y; j <= hi.y; ++j)
            for (int i = lo.x; i <= hi.x; ++i) {
                if (!candidates.erase(grid::pack(i, j))) continue;
                sites.emplace_back(i,j);
            }
    }
    if (survey && survey->cancelled()) return {};
    const RoadRuns runs(roads);
    const HoodLookup coverage(island,hoods);
    out.resize(sites.size());
    planBatch(sites.size(), [&](std::size_t index) {
        if (survey && survey->cancelled()) return;
        const int i = sites[index].x, j = sites[index].y;
        const auto site = farm(island.seed(), i, j);
        if (plan.frame().streaming && province::wilderness(island,site.site)) return;
        if (blocked(site.site) || island.shore(site.site) < 0.0 || !farmSite(island,hoods,roads,site,&runs)) return;
        const Farm f = farm(island, i, j);
        const std::vector<glm::dvec2> targets = nearestRoads(roads,runs,f.site);
        bool done = false;
        Rng random(rng::hash(island.seed(),i,j,0xF13D));
        const double side=random.chance(.5f) ? 1. : -1.;
        // Some drives follow the field boundaries, others take a
        // diagonal after clearing the yard. Keep both as fallbacks.
        const bool diagonal=random.chance(.53f);
        const double radius=random.uniform(17.f,36.f);
        for (std::size_t k=0;k<std::min(targets.size(),std::size_t(28)) && !done;++k)
            for (int attempt=0;attempt<6 && !done;++attempt) {
                if (survey && survey->cancelled()) return;
                auto pts=route(f,targets[k],diagonal!=(attempt>=2));
                if (pts.size()<2) continue;
                if (attempt>=4) {
                    const double toward=glm::dot(targets[k]-f.site,f.v);
                    if (std::abs(toward)<35.) continue;
                    const auto gate=f.site+f.v*std::copysign(26.,toward);
                    const auto d=targets[k]-gate;
                    const auto sideway=glm::normalize(glm::dvec2(-d.y,d.x));
                    pts={f.site,gate,gate+d*.5+sideway*std::min(165.,glm::length(d)*.32)*(attempt==4 ? 1. : -1.),targets[k]};
                } else curveFields(pts,attempt%2 ? -side : side,random);
                if (!endAtRoad(roads,runs,pts)) continue;
                Track tr{i,j,rounded(pts,radius)};
                if (std::any_of(tr.pts.begin(),tr.pts.end(),blocked) || !fits(coverage,island,tr.pts)) continue;
                tr.lo = tr.hi = tr.pts[0];
                for (const glm::dvec2 p : tr.pts) tr.lo = glm::min(tr.lo, p), tr.hi = glm::max(tr.hi, p);
                if (!clearOfRamps(roads,tr)) continue;
                if (std::any_of(parking.begin(),parking.end(),[&](glm::dvec2 p) {
                    if (glm::distance(p,glm::clamp(p,tr.lo,tr.hi))>54.) return false;
                    for (std::size_t k=1;k<tr.pts.size();++k)
                        if (segmentDistance(p,tr.pts[k-1],tr.pts[k])<54.) return true;
                    return false;
                })) continue;
                out[index] = std::move(tr);
                done = true;
            }
    });
    if (survey && survey->cancelled()) return {};
    std::erase_if(out, [](const Track& track) { return track.pts.empty(); });
    return out;
}

double trackDistance(const std::vector<Track>& tracks, glm::dvec2 p, double within) {
    double d = std::numeric_limits<double>::max();
    for (const Track& t : tracks) {
        if (p.x < t.lo.x - within || p.x > t.hi.x + within || p.y < t.lo.y - within || p.y > t.hi.y + within)
            continue;
        for (std::size_t k = 1; k < t.pts.size(); ++k) d = std::min(d, segmentDistance(p, t.pts[k - 1], t.pts[k]));
    }
    return d;
}

}                   

#pragma once

#include "plan.hpp"
#include "planning_batch.hpp"

namespace town::regional {

struct Crossing {
    LevelCrossing road;
    std::size_t sample;
    double sine;
    bool candidate;
};

inline auto roadCrossings(const Plan& plan,const LocalRail& net) {
    std::vector<std::vector<Crossing>> result(net.lines.size());
    const auto visit=[&](glm::dvec2 a,glm::dvec2 b,int ri) {
        const double len=glm::distance(a,b);
        if (len<.01) return;
        const int steps=std::max(1,int(std::ceil(len/90.)));
        grid::CellCoord prev{};
        for (int j=0;j<=steps;++j) {
            const auto p=glm::mix(a,b,double(j)/steps);
            const auto c=grid::cellAt(p.x,p.y);
            if (j && c==prev) continue;
            prev=c;
            for (int id:net.in(c)) {
                const auto& r=net.lines[id].route;
                for (auto k:r.segmentsIn(c)) {
                    const auto from=r.pts[k], to=r.pts[r.next(k)];
                    const auto hit=segmentCross(from,to,a,b);
                    if (!hit) continue;
                    const auto x=glm::mix(from,to,hit->x);
                    auto& list=result[id];
                    if (std::any_of(list.begin(),list.end(),[&](const auto& y) {
                        return glm::distance(y.road.centre,x)<.5;
                    })) continue;
                    const auto along=(b-a)/len;
                    const double sine=std::abs(glm::dot(along,r.normalAt(k)));
                    const auto* road=ri<0 ? nullptr : &plan.roads().roads[ri];
                    const double base=road ? surfaceHeight(plan.island(),plan.roads(),ri,x)
                                           : plan.island().ground(x)+.05;
                    const bool modest=!road || (!road->highwayRoute() && !road->slip &&
                        road->sidewalk==0. && road->width<=10. && !road->layer);
                    list.push_back({{x,along,road ? road->halfCorridor() : 2.,base},k,sine,modest && sine>.74});
                }
            }
        }
    };
    for (std::size_t i=0;i<plan.roads().roads.size();++i) {
        const auto& road=plan.roads().roads[i];
        for (std::size_t j=1;j<road.pts.size();++j) visit(road.pts[j-1],road.pts[j],int(i));
    }
    for (const auto& t:plan.tracks())
        for (std::size_t j=1;j<t.pts.size();++j) visit(t.pts[j-1],t.pts[j],-1);
    return result;
}

inline void grade(const Plan& plan,LocalRail& net,terrain::Island& land,
                  std::span<const Railway> reservations={}) {
    const auto crossings=roadCrossings(plan,net);
    auto cut=railCut(plan.railway());
    cut.approaches.resize(cut.pts.size());
    // Each closed section is followed by a disabled link. A false cut
    // between different routes would slice diagonally across the map.
    const auto gap=[&] {
        if (cut.pts.empty()) return;
        cut.pts.push_back(cut.pts.back());
        cut.floor.push_back(std::numeric_limits<float>::quiet_NaN());
        cut.widths.push_back(0);
        cut.approaches.push_back(0);
    };
    if (!cut.pts.empty()) {
        cut.pts.push_back(cut.pts.front());
        cut.floor.push_back(cut.floor.front());
        cut.widths.push_back(cut.widths.front());
        cut.approaches.push_back(0);
    }
    for (int id=0;id<int(net.lines.size());++id) {
        auto& line=net.lines[id];
        auto& r=line.route;
        const auto n=r.pts.size();
        const auto ix=[&](std::size_t i,int k){return (i+n+k)%n;};
        const double drop=.046*r.step;
        line.crossing.assign(n,0);
        r.bridge.assign(n,0);
        r.tunnel.assign(n,0);
        std::vector<double> base(n,-1.e6),g(n);
        const auto raise=[&](std::size_t i,int span,double h,int bridge) {
            for (int k=-span;k<=span+1;++k) {
                const auto j=ix(i,k);
                base[j]=std::max(base[j],h);
                r.bridge[j]=std::max(r.bridge[j],std::uint8_t(bridge));
            }
        };
        // A later line may cross an earlier one, so keep line order.
        // Within a line the terrain and reservation probes are independent.
        // Apply their overlapping vertical clearances in sample order.
        struct Clearance { double water=-1.e6,rail=-1.e6; };
        std::vector<Clearance> levels(n);
        r.ground.resize(n);
        planBatch<1600,128>(n,[&](std::size_t i) {
            const auto p=r.pts[i];
            const auto h=land.ground(p);
            r.ground[i]=float(h);
            g[i]=h+.48;
            auto& at=levels[i];
            if (h<1.) at.water=7.;
            if (const auto water=land.inlandWaterLevel(p)) at.water=std::max(at.water,*water+5.);
            const auto over=[&](const Railway& other,double reach) {
                if (const auto s=other.arcNear(p,reach); s>=0.) at.rail=std::max(at.rail,other.heightAt(s)+10.5);
            };
            const double clearance=line.regional()?r.step*.5+std::abs(line.mainOffset[i]):0.;
            over(plan.railway(),14.+clearance);
            for (const auto& reserve:reservations) over(reserve,14.+clearance);
            for (const auto l:net.in(grid::cellAt(p.x,p.y))) if (l<id) over(net.lines[l].route,11.+clearance);
        });
        for (std::size_t i=0;i<n;++i) {
            if (levels[i].water>-1.e6) raise(i,2,levels[i].water,1);
            if (levels[i].rail>-1.e6) raise(i,2,levels[i].rail,2);
        }
        // Clearance on a viaduct is a lower bound. On a minor level
        // road try a flush crossing only when both approaches permit it.
        const auto envelope=[&](auto& h,double sign) {
            if (h.empty()) return;
            for (int pass=0;pass<2;++pass) {
                auto prior=h.back();
                for (auto& level:h) prior=level=sign*std::max(sign*level,sign*prior-drop);
                prior=h.front();
                for (std::size_t i=n;i-->0;) prior=h[i]=sign*std::max(sign*h[i],sign*prior-drop);
            }
        };
        const auto stations=[&](auto& h) {
            for (const auto& st:r.stations) {
                const auto mid=std::size_t(std::lround(st.s/r.step));
                double top=-1.e6;
                for (int k=-4;k<=4;++k) top=std::max(top,h[ix(mid,k)]);
                for (int k=-4;k<=4;++k) h[ix(mid,k)]=top;
            }
        };
        envelope(g,-1.);
        for (std::size_t i=0;i<n;++i) g[i]=std::max(g[i],r.ground[i]-2.4);
        // A distant summit can lift the railway tens of metres above
        // a village on otherwise level ground. Work back from the highest
        // platform an accessible street approach permits. Trim the crest
        // before restoring the hard bridge and water clearance floors.
        if (line.regional()) {
            std::vector<double> ceiling(n,1.e6);
            for (std::size_t i=0;i<r.stations.size();++i) {
                const auto& walk=net.stations[line.firstStation+i].walk;
                const auto mid=std::size_t(std::lround(r.stations[i].s/r.step));
                const double level=walk.height+.153*glm::distance(walk.from,walk.to)-kPlatformUp;
                for (int k=-4;k<=4;++k) ceiling[ix(mid,k)]=level;
            }
            envelope(ceiling,-1.);
            for (std::size_t i=0;i<n;++i)
                g[i]=std::min(g[i],std::max(ceiling[i],double(r.ground[i])-27.));
        }
        std::vector<Crossing> possible;
        for (const auto& x:crossings[id]) {
            const auto i=x.sample;
            const auto& road=x.road;
            bool level=x.candidate && std::abs(road.height-r.ground[i])<.52 &&
                       std::abs(road.height-r.ground[r.next(i)])<.52;
            const double stationClear=line.regional()?390.:155.;
            for (const auto& st:r.stations) if (glm::distance(r.at(st.s),road.centre)<stationClear) level=false;
            for (const auto& other:crossings[id])
                if (&other!=&x && glm::distance(other.road.centre,road.centre)<75.) level=false;
            if (level) possible.push_back(x);
            else {
                const double margin=line.regional()?6.+std::abs(line.mainOffset[i]):6.;
                raise(i,int(std::ceil((road.halfWidth+margin)/(r.step*std::max(.07,x.sine))))+1,road.height+9.,2);
            }
        }
        const auto solve=[&] {
            for (std::size_t i=0;i<n;++i) g[i]=std::max(g[i],base[i]);
            for (int pass=0;pass<2;++pass) { envelope(g,1.); stations(g); }
            envelope(g,1.);
        };
        solve();
        // Pin both ends of each crossing during the final grade solve.
        // Nearby water and overpasses can defeat a flush crossing even
        // when all four samples initially look feasible. Re-solve after
        // each escalation, since it can invalidate another crossing.
        for (;;) {
            const auto pin=[&] {
                for (const auto& x:possible) for (int k=-1;k<=2;++k)
                    g[ix(x.sample,k)]=x.road.height-.115;
            };
            pin();
            envelope(g,-1.);
            pin();
            solve();
            bool raised=false;
            std::erase_if(possible,[&](const Crossing& x){
                for (int k=-1;k<=2;++k) {
                    const auto i=ix(x.sample,k);
                    if (std::abs(g[i]-(x.road.height-.115))>.005 || g[i]<r.ground[i]-2.4) {
                        raise(x.sample,2,x.road.height+9.,2);
                        raised=true;
                        return true;
                    }
                }
                return false;
            });
            if (!raised) break;
            solve();
        }
        for (const auto& x:possible) {
            line.signs.push_back(x.road);
            for (int k=-1;k<2;++k) line.crossing[ix(x.sample,k)]=1;
        }
        r.height.assign(g.begin(),g.end());
        for (std::size_t i=0;i<n;++i) {
            const auto j=r.next(i);
            if (!r.bridge[i] && (g[i]>r.ground[i]+8. || g[j]>r.ground[j]+8.)) r.bridge[i]=1;
        }
        auto& start=net.stations[line.firstStation];
        if (start.express>=0) {
            const auto& trunk=plan.railway();
            const auto level=trunk.heightAt(trunk.stations[start.express].s);
            if (std::abs(g.front()-level)>6.) {
                start.interchange=false;
                start.express=-1;
            }
        }
        for (std::size_t i=0;i<r.stations.size();++i) {
            const auto& st=r.stations[i];
            const auto a=r.at(st.s),side=r.normal(st.s)*double(st.side);
            const auto at=[&](double off){
                auto p=a+side*off;
                return glm::dvec3(p.x,r.heightAt(st.s)+kPlatformUp,p.y);
            };
            net.stations[line.firstStation+i].platform={at(5.43),at(4.1),side};
        }
        gap();
        for (std::size_t i=0;i<=n;++i) {
            const auto j=i%n;
            cut.pts.push_back(r.pts[j]);
            const bool level=line.crossing[j] || line.crossing[ix(j,-1)];
            cut.floor.push_back(float(g[j]+(level ? .09 : -.58)));
            cut.widths.push_back(6.7f+(line.regional()?std::abs(line.mainOffset[j]):0.f));
            cut.approaches.push_back(level ? 8.f : 0.f);
        }
    }
    gap();
    cut.buildIndex();
    land.carve(std::move(cut));
}
}

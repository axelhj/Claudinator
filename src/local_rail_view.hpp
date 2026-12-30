#pragma once

#include "gen/vegetation.hpp"
#include "plan.hpp"
#include "views.hpp"

namespace views {
inline View localRailView(View v,const town::Plan& plan) {
    const auto& rail=plan.localRail();
    const auto point=[&](glm::dvec2 at,double h) {
        return glm::vec3(at.x,h-plan.island().ground(at),at.y);
    };
    const std::string_view name=v.name;
    if (name=="local-regional" || name=="local-switch" || name=="local-level") {
        for (const auto& line:rail.lines) if (line.regional()) {
            const auto& route=line.route;
            if (name=="local-level" && !line.signs.empty()) {
                const auto& crossing=line.signs.front();
                const auto a=crossing.along;
                const auto side=glm::dvec2(-a.y,a.x);
                const auto eye=crossing.centre-16.*a+9.*side;
                return {v.name,point(eye,std::max(crossing.height+5.,plan.island().ground(eye)+3.)),
                        point(crossing.centre,crossing.height+.45),63.f};
            }
            const auto& stop=rail.stations[line.firstStation];
            const bool points=name=="local-switch";
            const double arc=stop.s+(points ? 188. : 0.);
            const auto p=route.at(arc),along=route.dir(arc),side=stop.platform.right;
            const auto eye=p-(points ? 32. : 54.)*along+(points ? 12. : 21.)*side;
            const double lift=points ? 11. : 33.;
            const auto h=route.heightAt(arc);
            return {v.name,point(eye,std::max(h+lift,plan.island().ground(eye)+4.)),
                    point(p+along*(points ? 3. : 80.),h+.45),63.f};
        }
    }
    if (name=="local-abutment") {
        double best=-1.e6;
        for (const auto& stop:rail.stations) {
            const auto& line=rail.lines[stop.line].route;
            const auto n=line.pts.size();
            const auto centre=std::size_t(std::lround(stop.s/line.step));
            for (int step=-12;step<=12;++step) {
                const auto i=(centre+n+step)%n;
                if (bool(line.bridge[(i+n-1)%n])==bool(line.bridge[i])) continue;
                const auto a=line.pts[i];
                const auto h=line.height[i];
                const auto forward=line.dir(double(i)*line.step)*(line.bridge[i] ? 1. : -1.);
                const auto side=line.normalAt(i)*(glm::dot(stop.platform.right,line.normalAt(i))>0. ? -1. : 1.);
                const auto eye=a+forward*13.8+side*19.;
                const auto base=plan.island().ground(a);
                const double grade=h-base;
                if (grade<1. || grade>10. || plan.island().ground(eye)>h+.6) continue;
                const double distance=std::abs(step*line.step);
                const double score=(glm::dot(a-line.at(stop.s),forward)>0. ? 5. : 0.)
                    -std::abs(distance-55.)*.081-std::abs(grade-6.);
                if (score<=best) continue;
                best=score;
                v={v.name,point(eye,std::max(h-1.6,plan.island().ground(eye)+2.4)),
                   point(a-forward*4.4,h-1.96),59.f};
            }
        }
        return v;
    }
    if (name=="bridge-bank") {
        const auto& roads=plan.roads();
        double best=-1.e6;
        int tried=0;
        for (const auto& deck:roads.viaducts) {
            if ((deck.river && !deck.pylons.empty()) || deck.a0-deck.s0<47.) continue;
            const auto& road=roads.roads[deck.road];
            double s=deck.a0-22.,arc=0.;
            for (std::size_t i=1;i<road.pts.size();++i) {
                const auto delta=road.pts[i]-road.pts[i-1];
                const auto len=glm::length(delta);
                if (arc+len<s || len<.01) { arc+=len; continue; }
                const auto along=delta/len;
                const auto centre=road.pts[i-1]+along*(s-arc);
                for (double sign:{-1.,1.}) {
                    const auto side=sign*glm::dvec2(-along.y,along.x);
                    const auto edge=centre+side*(road.width*.5);
                    const auto ground=plan.island().ground(edge);
                    const auto top=road.grade ? road.gradeAt(s) : deck.top(s,town::roadHeight(plan.island(),edge));
                    const auto toe=edge+side*10.;
                    const auto floor=plan.island().ground(toe);
                    if (top-ground<3.6 || top-ground>11. || std::abs(floor-ground)>2.6 ||
                        plan.nearRail(toe,5.) || plan.waterReserved(toe,1.)) continue;
                    const auto focus=edge+side*2.7;
                    const auto lo=grid::cellAt(edge.x-46.,edge.y-46.);
                    const auto hi=grid::cellAt(edge.x+46.,edge.y+46.);
                    struct Tree { glm::dvec2 p; double crown; };
                    std::vector<Tree> trees;
                    for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) {
                        const auto origin=grid::cellOrigin({x,z});
                        const auto plants=gen::plantCell(plan,{x,z},1);
                        for (const auto& g:plants.groups) if (gen::hasImpostor(g.model))
                            for (auto k=g.first;k<g.first+g.count;++k) {
                                const auto& t=plants.data[k];
                                const auto p=origin+glm::dvec2(t.pos.x,t.pos.z);
                                if (glm::distance(p,focus)<44.)
                                    trees.push_back({p,gen::crownReach(g.model)*t.scale});
                            }
                    }
                    for (double out:{18.,14.,22.,11.}) for (double up:{17.,22.,11.,-16.}) {
                        const auto eye=edge+side*out+along*up;
                        if (plan.island().ground(eye)>top) continue;
                        const double fit=.15*std::abs(out-18.)+.07*std::abs(up-17.);
                        double score=10.-fit;
                        for (const auto& tree:trees)
                            score-=4.*std::max(0.,tree.crown+3.8-town::segmentDistance(tree.p,eye,focus));
                        if (score<=best) continue;
                        best=score;
                        v={v.name,point(eye,std::max(top+2.,plan.island().ground(eye)+3.)),
                           point(focus,ground+.54*(top-ground)),62.f};
                    }
                    if (best>=8.5 || ++tried>=6) return v;
                }
                break;
            }
        }
        return v;
    }
    if (name=="local-crossing") for (const auto& line:rail.lines) if (!line.signs.empty()) {
        const auto& x=line.signs.front();
        return {v.name,point(x.centre+x.along*17.,x.height+2.7),point(x.centre,x.height+.45),63.f};
    }
    for (bool rural:{true,false}) for (const auto& stop:rail.stations) {
        if (stop.s!=0. || stop.interchange!=(name=="local-interchange")) continue;
        const auto& line=rail.lines[stop.line].route;
        const auto p=line.at(stop.s);
        const auto h=line.heightAt(stop.s);
        if (rural && !stop.interchange && (h-plan.island().ground(p)>3. || plan.railway().distance(p,100.)<100.)) continue;
        const auto side=stop.platform.right;
        if (stop.interchange)
            return {v.name,point(p+side*2.-line.dir(stop.s)*56.,h+29.),point(p+side*12.,h+1.),62.f};
        const auto along=line.dir(stop.s);
        if (name=="local-platform")
            return {v.name,point(p+side*2.7+along*7.9,h+2.44),point(p+side*4.26,h+2.47),63.f};
        return {v.name,point(p-side*13.+along*35.,h+5.4),point(p+side*2.+along*12.,h+1.6),59.f};
    }
    return v;
}
}

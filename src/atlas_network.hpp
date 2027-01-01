#pragma once

#include "continent.hpp"
#include "province_links.hpp"
#include "province_curves.hpp"
#include "world_atlas.hpp"

#include <map>
#include <stop_token>
#include <tuple>

namespace town::atlas {

struct Network {
    using Point=province::Point;
    using Key=province::Key;
    using Continent=province::Continent;
    enum Kind { Road, Highway, Rail };
    struct Link {
        Point a,b;
        Kind kind;
        bool main;
        bool trunk=true;
        std::uint64_t course=0;
        province::Alignment shape=province::Alignment::Original;
    };
    struct Area {
        unsigned chart;
        Key key;
        Point offset;
        double score;
    };
    struct Cell {
        std::vector<Link> lines;
        double score=0.;
    };
    using Tile=std::tuple<unsigned,int,int>;
    using Loaded=std::map<Tile,std::shared_ptr<const std::vector<Link>>>;
    Point centre{},half{};
    std::vector<Link> lines;
    std::vector<Area> areas;

    // Show every shared gate. Between gates the distant map follows
    // the same trunk tree and the same preferred rail stops. Switchbacks
    // and local detours arrive with the detailed street map.
    static Cell trace(const terrain::Island& land,const Continent::Entry& entry) {
        const auto& area=entry.area;
        Cell cell;
        if (area.outlets.empty() && area.settlements.size()<2) return cell;
        std::vector<province::Terminal> stops;
        for (const auto& g:area.outlets) stops.push_back({g.at,true,g.highway});
        for (const auto& t:area.settlements) stops.push_back({t.centre,false,false,t.population});
        for (const auto& f:entry.fields) stops.push_back({f.accessEnd(),false,false,20000});
        const Point mid=province::centre(area.key);
        const bool coast=land.shore(mid)<230000.;
        const auto dry=[&](Point a,Point b) {
            if (!coast) return true;
            const int n=int(std::ceil(glm::distance(a,b)/17000.));
            for (int i=1;i<n;++i)
                if (land.shore(glm::mix(a,b,double(i)/n))<0.) return false;
            return true;
        };
        province::AlignmentSeries series;
        province::linkRoutes(stops,[&](int i,int j,bool fast) {
            const auto& a=stops[i];
            const auto& b=stops[j];
            if (!dry(a.at,b.at)) return false;
            const bool main=a.edge || b.edge || (a.population>8000 && b.population>8000);
            const auto seed=rng::hash(area.id,i,j,0x5550);
            const auto shape=series.next(seed,fast);
            series.accept(shape);
            cell.lines.push_back({a.at,b.at,fast ? Highway : Road,main,true,seed,shape});
            if (!fast && glm::distance(a.at,b.at)>11500.) {
                const auto p=(a.at+b.at)*.5;
                const auto d=glm::normalize(b.at-a.at);
                const auto side=Point(-d.y,d.x)*6200.;
                const double h=land.ground(p),peak=std::max(land.ground(p-side),land.ground(p+side));
                cell.score=std::max(cell.score,peak+std::min(peak-h,850.));
            }
            return true;
        });
        for (const auto axis:{Point(0.,1.),Point(1.,0.)}) {
            std::optional<Point> a,b;
            for (const auto& g:area.outlets) if (g.rail) {
                if (g.outward==-axis) a=g.at;
                if (g.outward==axis) b=g.at;
            }
            if (!a && !b) continue;
            const auto first=a.value_or(mid),last=b.value_or(mid);
            double best=1.e12;
            std::optional<Point> station;
            for (const auto& t:area.settlements) {
                const double score=province::railStopRank(t.centre,t.population,first,last,mid);
                if (score<best && (!a || dry(first,t.centre)) && (!b || dry(last,t.centre)))
                    best=score,station=t.centre;
            }
            const int row=axis.x==0. ? area.key.x : area.key.y;
            const bool main=row%2==0,trunk=row%4==0;
            if (station) {
                if (a) cell.lines.push_back({*a,*station,Rail,main,trunk});
                if (b) cell.lines.push_back({*station,*b,Rail,main,trunk});
            } else if (a && b && dry(*a,*b)) cell.lines.push_back({*a,*b,Rail,main,trunk});
        }
        return cell;
    }

    class Cache {
        struct Item { std::uint64_t seed=0; int index=-1; Cell cell; };
        std::vector<Item> cells_;
    public:
        explicit Cache(unsigned count=16384):cells_(std::max(count,1u)) {}
        const Cell& get(const terrain::Island& land,unsigned id,Key k,const Continent* continent) {
            constexpr int side=Continent::side,r=Continent::radius;
            const int index=(int(id)*side+k.y+r)*side+k.x+r;
            auto& out=cells_[index%cells_.size()];
            if (out.seed==land.seed() && out.index==index) return out.cell;
            out.seed=land.seed();
            out.index=index;
            auto known=continent ? continent->lookup(k) : nullptr;
            if (land.shore(province::centre(k))< -240000.) out.cell={};
            else if (known) out.cell=trace(land,*known);
            else {
                Continent::Entry entry{province::survey(land,k),{}};
                province::surveyFields(land,entry.area,entry.fields);
                out.cell=trace(land,entry);
            }
            return out.cell;
        }
    };

    static bool enabled(Camera view,Point size) {
        return !view.full(size) && std::min(size.x,size.y)*view.mpp<kChartSpan*1.17 &&
               std::max(size.x,size.y)*view.mpp<kChartSpan*2.35;
    }
    bool covers(Camera view,Point size) const {
        return glm::all(glm::lessThanEqual(glm::abs(view.centre-centre)+view.mpp*.5*size,half));
    }
    static Network viewport(Camera view,Point size) {
        Network result;
        result.centre=view.centre;
        result.half=size*view.mpp*.56;
        return result;
    }
    static Network make(RegionFrame from,Camera view,Point size,std::shared_ptr<Cache> cache,
                        std::shared_ptr<const Continent> continent={},std::stop_token stop={},Loaded loaded={}) {
        auto result=viewport(view,size);
        const auto frames=planet(from.worldSeed);
        const auto lo=view.centre-result.half,hi=view.centre+result.half;
        const auto first=Key(glm::floor(lo/kChartSpan+.5)),last=Key(glm::floor(hi/kChartSpan+.5));
        for (int z=first.y;z<=last.y;++z) for (int x=first.x;x<=last.x;++x) {
            const Point offset=Point(x,z)*kChartSpan;
            const auto& frame=frames[locate(from,offset).region];
            const auto land=province::terrainBase(frame);
            const auto* local=continent && continent->matches(frame) ? continent.get() : nullptr;
            const auto a=glm::max(province::cell(lo-offset),Key(-Continent::radius));
            const auto b=glm::min(province::cell(hi-offset),Key(Continent::radius));
            for (int j=a.y;j<=b.y;++j) for (int i=a.x;i<=b.x;++i) {
                if (stop.stop_requested()) return {};
                const auto& data=cache->get(land,frame.id,{i,j},local);
                const auto known=loaded.find({frame.id,i,j});
                if (known!=loaded.end()) for (auto line:*known->second) {
                    line.a+=offset;
                    line.b+=offset;
                    if (glm::any(glm::lessThan(glm::max(line.a,line.b),lo)) ||
                        glm::any(glm::greaterThan(glm::min(line.a,line.b),hi))) continue;
                    result.lines.push_back(line);
                }
                for (auto line:data.lines) {
                    if (line.kind!=Rail && known!=loaded.end()) continue;
                    line.a+=offset;
                    line.b+=offset;
                    const double length=glm::distance(line.a,line.b);
                    // At intermediate scales, trace the same broad sweeps
                    // between gates while waiting for the surveyed pavement.
                    const bool fast=line.kind==Highway;
                    const auto style=line.shape;
                    if (line.kind!=Rail && view.mpp<2900. && length>8000. &&
                        style!=province::Alignment::Original && style!=province::Alignment::Straight) {
                        const int count=int(std::ceil(length/std::max(140.,view.mpp*2.)));
                        const province::Course shape(line.course,style,fast,length,1.,view.mpp);
                        const auto a=line.a,b=line.b,d=(b-a)/length;
                        const Point normal(-d.y,d.x);
                        for (int k=1;k<count;++k) {
                            const double t=double(k)/count;
                            const auto p=glm::mix(a,b,t)+normal*shape.at(length*t);
                            if (province::cell(p-offset)!=Key(i,j)) continue;
                            result.lines.push_back({line.a,p,line.kind,line.main});
                            line.a=p;
                        }
                    }
                    result.lines.push_back(line);
                }
                if (data.score>0.) result.areas.push_back({frame.id,{i,j},offset,data.score});
            }
        }
        std::stable_sort(result.areas.begin(),result.areas.end(),[](auto a,auto b){return a.score>b.score;});
        return result;
    }
};

}

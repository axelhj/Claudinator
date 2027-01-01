#include "province_routes.hpp"

#include "intercity.hpp"
#include "province_corridor.hpp"
#include "province_curves.hpp"
#include "planning_batch.hpp"
#include "rng.hpp"

#include "province_links.hpp"

namespace town::province {
namespace {

void append(RoadNet& net,std::vector<Point> pts,double width,bool highway,int town=-1) {
    if (pts.size()<2) return;
    auto& r=net.roads.emplace_back(highway ? RoadKind::Highway : RoadKind::Arterial,width,0.,-1,false,
                                  std::move(pts),0,town);
    r.continental=true;
    r.intercity=highway || width>=kIntercityArterialWidth;
}

std::vector<Terminal> terminals(const Sketch& area,const Survey& survey,
                                const std::vector<Airfield>& fields,RoadNet& net) {
    std::vector<Terminal> result;
    for (const auto& outlet:area.outlets) {
        const auto p=outlet.at;
        // Approach shared gates squarely on both sides. The grade solver
        // pins both roads to exactly the same terrain height at the seam.
        const auto q=p-outlet.outward*768.;
        if (!survey.dry(p,q,10.,80.)) continue;
        append(net,{p,q},outlet.highway ? kHighwayWidth : kCountryWidth,outlet.highway);
        result.push_back({q,true,outlet.highway,0,-outlet.outward});
    }
    for (const auto& t:area.settlements) {
        if (t.town<0) continue;
        Point q=t.anchor;
        const auto delta=t.anchor-t.centre;
        const double sign=delta.x<0. ? -1. : 1.;
        const auto level=survey.height(t.anchor);
        double best=1.e6;
        for (auto out:{Point(sign,0.),Point(sign,.72),Point(sign,-.72),Point(0.,-1.),Point(0.,1.)}) {
            const auto p=t.anchor+glm::normalize(out)*384.;
            if (!survey.dry(t.anchor,p,10.,48.)) continue;
            const auto rise=std::abs(survey.height(p)-level);
            if (rise<best) best=rise,q=p;
            if (rise<28.) break;
        }
        if (q!=t.anchor) append(net,{t.anchor,q},kCountryWidth,false,t.town);
        result.push_back({q,false,false,t.population});
    }
    for (int k:area.airfields) {
        const auto& f=fields[k];
        const auto gate=f.gate(),exit=f.accessEnd();
        const auto start=f.at(kGateU,f.apronTo()+65.);
        const auto control=exit-f.side*135.;
        std::vector<Point> approach{gate,start};
        for (int i=1;i<=16;++i) {
            const double t=i/16.,s=1.-t;
            approach.push_back(start*(s*s*s)+(start+f.side*135.)*(3.*s*s*t)+control*(3.*s*t*t)+exit*(t*t*t));
        }
        append(net,std::move(approach),10.,false);
        result.push_back({exit,false,false,20000});
    }
    return result;
}

void chord(std::vector<Point>& line,Point end,bool fast,std::uint64_t seed,double strength) {
    const auto a=line.back();
    const double length=glm::distance(a,end);
    if (length<.001) return;
    const auto n=side((end-a)/length);
    Rng rng(seed);
    const double phase=rng.uniform(-3.f,3.f);
    const double wave=fast ? rng.uniform(3600.f,6200.f) : rng.uniform(920.f,1690.f);
    const double height=strength*std::min(length*.024,wave*(fast ? .024 : .033));
    const int steps=std::max(1,int(std::ceil(length/(fast ? 62. : 38.))));
    for (int k=1;k<steps;++k) {
        const double t=double(k)/steps,s=length*t;
        const double ease=glm::smoothstep(0.,std::min(wave,length*.5),std::min(s,length-s));
        const double angle=6.28318530718*s/wave;
        const double offset=.68*std::sin(angle+phase)+1.2*std::sin(.43*angle-phase)+.28*std::sin(1.37*angle);
        line.push_back(glm::mix(a,end,t)+n*(offset*height*ease));
    }
    line.push_back(end);
}

void sweep(std::vector<Point>& line,Point end,bool fast,std::uint64_t seed,double strength,Alignment style) {
    if (style==Alignment::Original) return chord(line,end,fast,seed,strength);
    const auto a=line.back();
    const double distance=glm::distance(a,end);
    if (distance<.001) return;
    if (style==Alignment::Hairpin && strength==1. && distance>9500.) {
        Rng rng(rng::hash(seed,0x119D));
        const double centre=rng.uniform(.31f,.69f),half=rng.uniform(720,1260)/distance;
        const auto from=glm::mix(a,end,centre-half),to=glm::mix(a,end,centre+half);
        sweep(line,from,false,seed,strength,Alignment::Winding);
        const double angle=rng.uniform(65,75)*(std::numbers::pi/180.);
        reversal(line,to,rng.chance(.5f) ? angle : -angle);
        return sweep(line,end,false,seed+1,strength,Alignment::Winding);
    }
    const auto normal=side((end-a)/distance);
    const Course course(seed,style,fast,distance,strength);
    const int steps=std::max(1,int(std::ceil(distance/(fast ? 44. : 27.))));
    for (int k=1;k<steps;++k) {
        const double t=double(k)/steps;
        line.push_back(glm::mix(a,end,t)+normal*course.at(t*distance));
    }
    line.push_back(end);
}

std::vector<Point> smooth(const std::vector<Point>& path,bool fast,std::uint64_t seed,double strength,Alignment style) {
    std::vector<Point> out{path.front()};
    for (std::size_t k=1;k+1<path.size();++k) {
        const auto p=path[k],a=path[k-1],b=path[k+1];
        const double radius=std::min({(fast ? 1800. : 900.)*std::max(.22,std::abs(strength)),
                                      glm::distance(p,a)*.29,glm::distance(p,b)*.29});
        if (radius<1.) { chord(out,p,fast,seed+k,0.); continue; }
        const auto from=p+glm::normalize(a-p)*radius,to=p+glm::normalize(b-p)*radius;
        sweep(out,from,fast,seed+k,strength,style);
        const int steps=std::max(20,int(std::ceil(radius/(fast ? 20. : 12.))));
        for (int j=1;j<=steps;++j) {
            const double t=double(j)/steps;
            out.push_back(glm::mix(glm::mix(from,p,t),glm::mix(p,to,t),t));
        }
    }
    sweep(out,path.back(),fast,seed,strength,style);
    return out;
}

class Branches {
    struct Arm {
        std::size_t road;
        bool reverse;
    };
    const RoadNet& net_;
    const Survey& survey_;
    std::vector<std::optional<Arm>> arms_;
    struct Join {
        Point at;
        std::size_t road;
        double level;
    };
    std::vector<Join> used_;
public:
    Branches(const Survey& survey,const RoadNet& net,int count):net_(net),survey_(survey),arms_(count) {}

    Terminal exit(int index,Terminal source,Point goal) const {
        if (!source.edge || !arms_[index]) return source;
        const auto [road,reverse]=*arms_[index];
        const auto& line=net_.roads[road].pts;
        const auto at=[&](std::size_t k){return line[reverse ? line.size()-1-k : k];};
        double length=0.,best=1.e30;
        source.inward={};
        source.branch=true;
        for (std::size_t k=1;k+1<line.size();++k) {
            const auto p=at(k),prev=at(k-1),next=at(k+1);
            length+=glm::distance(p,prev);
            if (length>35000.) break;
            if (length<950. || std::min(glm::distance(p,prev),glm::distance(p,next))<21.) continue;
            const auto target=goal-p;
            const auto distance=glm::length(target);
            if (distance<1250. || glm::dot(next-p,p-prev)<.82*glm::distance(next,p)*glm::distance(p,prev)) continue;
            const auto along=glm::normalize(next-prev);
            const auto slope=glm::dot(along,target)/distance;
            const double score=distance+.18*length+4800.*slope*slope;
            if (score>best) continue;
            const auto out=side(along)*(glm::dot(side(along),target)<0. ? -1. : 1.);
            if (glm::dot(target,out)<220. || !survey_.dry(p,p+out*220.,23.,65.)) continue;
            if (std::any_of(used_.begin(),used_.end(),[&](const auto& q){return glm::distance(p,q.at)<680.;})) continue;
            const auto hill=std::abs(survey_.height(prev)-survey_.height(next))/glm::distance(prev,next);
            auto rank=score+15000.*std::max(0.,hill-.05);
            if (rank<best && net_.roads[road].kind==RoadKind::Highway) {
                // Both joins pin the highway to ground. A flat spot can
                // still force the intervening kilometre up a steep grade.
                const auto height=survey_.height(p);
                double excess=0.;
                for (const auto& q:used_) if (q.road==road)
                    excess=std::max(excess,std::abs(height-q.level)-gradeLimit(true)*glm::distance(p,q.at));
                rank+=210.*excess;
            }
            if (rank<best) best=rank,source.at=p,source.inward=out;
        }
        return source;
    }

    void mark(int index,const Terminal& stop,bool reverse) {
        if (!stop.edge) return;
        if (!arms_[index]) arms_[index]=Arm{net_.roads.size()-1,reverse};
        used_.push_back({stop.at,arms_[index]->road,survey_.height(stop.at)});
    }
};

void connect(const Survey& survey,const Sketch& area,RoadNet& net,const std::vector<Terminal>& stops) {
    Branches branches(survey,net,int(stops.size()));
    AlignmentSeries series;
    linkRoutes(stops,[&](int i,int j,bool fast) {
        const auto a=branches.exit(i,stops[i],stops[j].at);
        const auto b=branches.exit(j,stops[j],a.at);
        if (glm::distance(a.at,b.at)<1.) return false;
        auto via=survey.route(a.at,b.at,fast ? 35. : 18.,gradeLimit(fast));
        if (via.empty()) return false;
        const auto extend=[&](const Terminal& stop,Point next,bool first) {
            if (!stop.edge) return;
            const auto run=stop.branch ? (fast ? 1470. : 410.) : (fast ? 7000. : 2420.);
            const auto lead=std::min({run,glm::distance(next,stop.at)*.21,glm::dot(next-stop.at,stop.inward)*.9});
            if (lead<190.) return;
            const auto p=stop.at+stop.inward*lead;
            if (survey.dry(stop.at,p,38.,210.) && survey.dry(p,next,38.,430.))
                via.insert(first ? via.begin()+1 : via.end()-1,p);
        };
        extend(a,via[1],true);
        extend(b,via[via.size()-2],false);
        const bool major=a.edge || b.edge || (a.population>8000 && b.population>8000);
        const auto seed=rng::hash(area.id,i,j,0x5550);
        constexpr double original[]{1.,.22,0.};
        constexpr double varied[]{1.,-.86,.60,-.45,.22,0.};
        const auto style=series.next(seed,fast);
        const auto choices=style==Alignment::Original ?
            std::span<const double>(original) : std::span<const double>(varied);
        for (double strength:choices) {
            auto line=smooth(via,fast,seed,strength,style);
            bool clear=true;
            for (std::size_t k=1;k<line.size();++k) {
                if (survey.dry(line[k-1],line[k],fast ? 14. : 9.,145.)) continue;
                clear=false;
                break;
            }
            if (!clear) continue;
            followValleys(survey,line,fast);
            if (fast && (style==Alignment::Winding || style==Alignment::Sweeping)) followBeach(survey,line);
            const double width=fast ? kHighwayWidth : major ? kIntercityArterialWidth :
                               (6.2+.22*double(seed%9));
            append(net,std::move(line),width,fast);
            series.accept(style);
            branches.mark(i,a,false);
            branches.mark(j,b,true);
            return true;
        }
        return false;
    });
}

}

void buildRoutes(const Plan& plan,std::span<const Sketch> sketches,terrain::Island& land,RoadNet& net) {
    // Survey each province independently. Publish in map order because
    // road IDs determine junction layers, signs and traffic seeds.
    std::vector<RoadNet> parts(sketches.size());
    planBatch<1,1>(parts.size(),[&](std::size_t i) {
        const auto& area=sketches[i];
        const Survey survey(land,area,plan.airfields());
        auto nodes=terminals(area,survey,plan.airfields(),parts[i]);
        connect(survey,area,parts[i],nodes);
    });
    for (auto& part:parts) for (auto& road:part.roads) net.roads.push_back(std::move(road));
}

}

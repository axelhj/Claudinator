#include "province_survey.hpp"
#include "city_mix.hpp"
#include "city_siting.hpp"
#include "geography.hpp"
#include "campaign_bases.hpp"
#include "continental_headlands.hpp"
#include "continent.hpp"
#include "continental_plains.hpp"

#if defined(__APPLE__)
#include <pthread/qos.h>
#endif

#include "noise.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

namespace town::province {
namespace {
constexpr std::array<Key,4> sides{{{1,0},{-1,0},{0,1},{0,-1}}};
std::uint64_t identity(const terrain::Island& land,Key k) {
    return rng::hash(land.seed(),0xC417,k.x,k.y);
}

using terrain::outer::headlands::Shore;
Shore coast(const terrain::Island& land,Point p) {
    if (!land.regional()) return {land.shore(p),Shore::Established};
    return terrain::outer::headlands::sample(land.seed(),p,-land.beachDir());
}

std::optional<Outlet> boundary(const terrain::Island& land,Key a,Key direction) {
    const auto b=a+direction, owner=glm::min(a,b);
    const bool east=direction.x!=0;
    const auto id=rng::hash(identity(land,owner),0x6E27,int(east));
    Rng r(id);
    const Point normal=east ? Point(1,0) : Point(0,1),tangent(normal.y,normal.x);
    const auto edge=centre(owner)+normal*(span*.5);
    const int row=east ? owner.y : owner.x;
    const bool primary=(row%3)==0 || r.uniform()<.36f;
    const bool rail=(row%2)==0 || r.uniform()<.22f;
    Point selected{};
    double best=1.e10;
    auto priority=Shore::Offshore;
    const double bias=r.uniform(-.24f,.24f)*span;
    for (int i=0;i<15;++i) {
        const double offset=(i-7+r.uniform(-.34f,.34f))*span*.048;
        const Point p=edge+tangent*offset;
        const auto shore=coast(land,p);
        if (shore.distance<1500. || shore.priority<priority) continue;
        const double h=land.ground(p);
        if (h<2.) continue;
        double score=h*.15+std::abs(offset-bias)*.003;
        bool dry=true;
        for (double d:{-8400.,-1800.,-280.,280.,1800.,8400.}) {
            const auto q=p+normal*d;
            const double level=land.ground(q);
            if (level<1. || land.reservesWater(q,24.)) { dry=false; break; }
            score+=std::abs(level-h)*std::min(1.,500./std::abs(d));
        }
        if (dry && (score<best || priority<shore.priority)) {
            best=score;
            selected=p;
            priority=shore.priority;
        }
    }
    if (best>=1.e10) return {};
    return Outlet{selected,Point(direction),primary,rail};
}

double suitability(const terrain::Island& land,Point p,double shore,int population) {
    const bool city=population>=60000;
    const double reach=city ? 800. : population>=3000 ? 400. : 150.;
    if (shore<reach*.9 || land.reservesWater(p,reach*.45)) return -1.;
    const double h=land.ground(p);
    if (h<3.) return -1.;
    double slope=0.;
    int wet=0;
    for (const Key d:sides) {
        const double inner=land.ground(p+Point(d)*55.);
        if (std::abs(inner-h)>7.1) return -1.;
        const Point q=p+Point(d)*reach;
        const auto edge=land.ground(q);
        if (edge<=.5 || land.reservesWater(q,32.)) {
            if (++wet>int(city)) return -1.;
        } else slope=std::max(slope,std::abs(edge-h)/reach);
    }
    if (slope>.18) return -1.;
    return 1.65-4.*slope-.42*glm::smoothstep(80.,1280.,h)+.42*(1.-glm::smoothstep(1200.,9000.,shore));
}

bool runway(const terrain::Island& land,Airfield& f) {
    double low=1.e8,high=-1.e8;
    const auto test=[&](Point p) {
        const auto h=land.ground(p);
        low=std::min(low,h);
        high=std::max(high,h);
        return h>1.8 && high-low<(f.widebodyAirport()?48.:27.) && !land.reservesWater(p,35.);
    };
    if (!test(f.centre) || !test(f.accessEnd())) return false;
    const auto inspect=[&](const auto& pad) {
        const auto v=Point(-pad.axis.y,pad.axis.x);
        const int n=std::max(3,int(std::ceil(pad.half.x/120.)));
        for (int i=-n;i<=n;++i) for (double j:{-1.,0.,1.})
            if (!test(pad.centre+pad.axis*(pad.half.x*i/n)+v*(pad.half.y*j))) return false;
        return true;
    };
    if (!inspect(f.pad()) || (f.widebodyAirport() && !inspect(f.crossPad()))) return false;
    f.height=std::max(3.,.5*(low+high));
    return std::abs(land.ground(f.accessEnd())-f.height)<16.;
}
}

terrain::Island terrainBase(const RegionFrame& frame) {
    terrain::Island land(frame.terrainSeed,frame.coreBounds(),
                         frame.population>=3000000 ? 48000. : terrain::kMainlandRadius,frame.home());
    land.setRegional();
    if (frame.jungle()) land.setJungle();
    if (frame.desert()) land.setDesert();
    return land;
}

double wildShare(const terrain::Island& land,Key k) {
    Rng climate(rng::hash(identity(land,k),0x7423));
    const auto profile=terrain::geography::at(land.seed(),centre(k));
    const double share=glm::clamp(climate.uniform(.10f,.90f)+.46*(profile.wild-1.),.04,.93);
    return land.desert() ? .48+.53*share : land.jungle() ? .38+.62*share : share;
}

bool wilderness(const terrain::Island& land,Point p) {
    const auto k=cell(p);
    const auto v=p/span+.5;
    const auto t=glm::smoothstep(Point(.82),Point(1.),glm::fract(v));
    double share=wildShare(land,k);
    if (t.x>0.) share=glm::mix(share,wildShare(land,k+Key(1,0)),t.x);
    if (t.y>0.) share=glm::mix(share,glm::mix(wildShare(land,k+Key(0,1)),
                                              wildShare(land,k+Key(1,1)),t.x),t.y);
    const double n=noise::fbm(rng::hash(land.seed(),0xFD21),p/39500.,4);
    return n<(share-.5)*.49;
}

// Lay out the city rings and industrial sector with the continental
// survey. Offsets follow the market if detailed siting moves its centre.
static Bypass cityBypass(const Settlement& city,bool tropical) {
    const auto id=city.id;
    const int population=city.catchment;
    Bypass plan;
    if (population<12500) return plan;
    plan.radius=tropical ? std::clamp(std::sqrt(double(population))*5.2,820.,2020.) :
        std::clamp(std::sqrt(double(population))*CityMix(id,population).scale,1200.,12800.);
    // Scale after applying the radius cap to preserve the same density.
    plan.radius*=city.urbanScale();
    const double phase=Rng(rng::hash(id,0xC19)).uniform(0.f,6.283185f);
    plan.industrialBearing=phase;
    if (plan.radius<3800.) return plan;
    if (plan.radius>=5100.) {
        const double distance=std::clamp(plan.radius*.215,1590.,3600.);
        const int count=std::clamp(int(4.*distance/840.),12,18);
        for (int i=0;i<count;++i) {
            const double angle=phase+2.*std::numbers::pi*(i+.4)/count;
            const double r=distance*(1.+.082*std::sin(3.*angle+phase)+.045*std::sin(5.*angle));
            plan.inner.push_back(Point(std::cos(angle),std::sin(angle))*r);
        }
    }
    const double reach=plan.radius*.63;
    const int sectors=std::clamp(int(4.*reach/1000.),12,36);
    for (int i=0;i<sectors;++i) {
        const double angle=phase+2.*std::numbers::pi*i/sectors;
        const double r=reach*(1.+.094*std::sin(3.*angle)+.056*std::sin(5.*angle+phase));
        plan.outer.push_back(Point(std::cos(angle),std::sin(angle))*r);
    }
    return plan;
}

Sketch survey(const terrain::Island& land,Key k,bool connections) {
    Sketch out{k,identity(land,k),wildShare(land,k),{},{},{}};
    const auto c=centre(k);
    if (std::max(std::abs(c.x),std::abs(c.y))>kChartSpan*.5) return out;

    // Existing towns and road crossings retain their rank within a
    // province shared by an established coast and a new headland.
    struct Candidate { Point at; double score,shore; std::uint64_t id; };
    std::vector<Candidate> suitable;
    auto priority=Shore::Offshore;
    for (int i=0;i<64;++i) {
        const auto id=rng::hash(out.id,0xF311,i);
        Rng r(id);
        const auto p=c+Point{i%8-3.5+r.uniform(-.22f,.22f),i/8-3.5+r.uniform(-.22f,.22f)}*30300.;
        if (wilderness(land,p)) continue;
        const auto shore=coast(land,p);
        if (shore.distance<350. || shore.priority<priority) continue;
        const double grade=suitability(land,p,shore.distance,180);
        if (grade<0.) continue;
        if (priority<shore.priority) {
            suitable.clear();
            priority=shore.priority;
        }
        suitable.push_back({p,grade+.33*r.uniform(),shore.distance,id});
    }
    if (!suitable.empty() && priority<Shore::Established && priority<coast(land,c).priority) suitable.clear();
    Rng r(rng::hash(out.id,0xCA93));
    const double cityWeight=terrain::geography::at(land.seed(),c).cities;
    int cities=r.uniform()<(land.jungle()?.31f:.46f)*(1.27-out.wilderness)*cityWeight ? 1 : 0;
    if (connections || (cities && !suitable.empty())) for (const Key d:sides)
        if (const auto link=boundary(land,k,d)) out.outlets.push_back(*link);
    if (cities) rankCapital(land,suitable,out);
    else std::sort(suitable.begin(),suitable.end(),[](auto a,auto b){return a.score!=b.score?a.score>b.score:a.id<b.id;});
    if (!connections) out.outlets.clear();
    int markets=std::min(3,int(suitable.size()/9)+(r.uniform()>.42f?1:0));
    const auto count=std::min(suitable.size(),std::size_t(2.+25.*(1.-out.wilderness)));
    for (auto v:suitable) {
        if (out.settlements.size()>=count) break;
        Rng local(v.id);
        int pop=local.uniform()<.4f ? local.range(30,180) : local.range(190,2300);
        if (cities>0 && suitability(land,v.at,v.shore,100000)>=0.) {
            const float size=local.uniform();
            pop=land.jungle()?local.range(62000,141000):int(69000+size*size*1430000);
            --cities;
        } else if (markets>0 && suitability(land,v.at,v.shore,5000)>=0.) {
            pop=local.range(3100,49500);
            --markets;
        } else if (local.uniform()>.58f && suitable.size()>12) continue;
        auto& settlement=out.settlements.emplace_back(Settlement{v.id,v.at,pop,v.at});
        settlement.population=urbanPopulation(v.id,pop);
        settlement.bypass=cityBypass(settlement,land.jungle());
    }
    beachMarkets(land,out);
    return out;
}

static void regularFields(const terrain::Island& land,Sketch& s,std::vector<Airfield>& fields) {
    if (s.settlements.empty()) return;
    const auto n=s.settlements.size();
    const auto biggest=std::max_element(s.settlements.begin(),s.settlements.end(),
             [](auto& a,auto& b){return a.population<b.population;});
    const bool city=biggest->population>=60000;
    const bool remote=land.desert() || land.jungle();
    // In outlying climates a strip serves a whole region. A market town
    // occasionally hosts one, while a hamlet is an exceptional case.
    // Use a separate draw so thinning never moves a retained runway.
    const bool market=biggest->population>=3000;
    const auto count=std::min(4,1+int(n/7));
    for (int i=0;i<count;++i) {
        Rng r(rng::hash(s.id,0x410B,i));
        const auto& hub=i?s.settlements[i*n/count]:*biggest;
        const bool military=i==count-1 && i>0 && r.uniform()<(remote ? .43f : .46f);
        if (remote) {
            if (i>0 && !military) continue;
            const float odds=military ? (land.desert() ? .19f : .135f) : city ? (land.jungle()?.76f:.63f) :
                             market ? (land.jungle()?.09f:.076f) : .009f;
            if (!Rng(rng::hash(s.id,0xF13D,i)).chance(odds)) continue;
        }
        const bool large=!i && (city || ((!remote || market) && r.uniform()<.2f));
        const bool wide=large && (hub.catchment>440000 || r.uniform()<.45f);
        Airfield f;
        f.town=-1;
        f.military=military;
        f.businessJet=!military && !large && r.uniform()<.68f;
        f.length=military ? kBaseLength : wide ? kHubLength : large ? 3200. : kStripLength;
        f.width=military ? kBaseWidth : large ? kHubWidth : kStripWidth;
        for (int trial=0;trial<48;++trial) {
            if (trial==28 && f.length>kStripLength && !military) {
                f.length=kStripLength; f.width=kStripWidth;
            }
            const double bearing=r.uniform(0.f,6.283185f);
            const double reach=hub.population>60000 ? r.uniform(12800.f,29000.f) : r.uniform(3400.f,17100.f);
            const auto p=hub.centre+Point(std::cos(bearing),std::sin(bearing))*reach;
            const auto delta=glm::abs(p-centre(s.key));
            if (std::max(delta.x,delta.y)>span*.5-5200. || land.shore(p)<f.length*.56) continue;
            if (std::any_of(s.settlements.begin(),s.settlements.end(),[&](auto& t){
                return glm::distance(p,t.centre)<(t.population>60000?12500.:t.population>3000?4100.:2700.);
            })) continue;
            if (std::any_of(s.airfields.begin(),s.airfields.end(),[&](int j){
                return glm::distance(p,fields[j].centre)<28500.;
            })) continue;
            f.centre=p;
            const double course=r.uniform(0.f,3.141593f);
            f.along={std::cos(course),std::sin(course)};
            f.side={-f.along.y,f.along.x};
            if (!runway(land,f)) continue;
            s.airfields.push_back(int(fields.size()));
            fields.push_back(f);
            break;
        }
    }
}

static Key findStart(const terrain::Island& land) {
    Rng rng(rng::hash(land.seed(),0xDEF7));
    for (int i=0;i<480;++i) {
        constexpr int edge=int(kChartSpan/(span*2.))-3;
        const Key key{rng.range(-edge,edge),rng.range(-edge,edge)};
        // Preserve the established home search sequence. A new cape
        // may support cities but cannot displace an existing start.
        if (terrain::outer::headlands::settled(land.seed(),centre(key),-land.beachDir())<50000.) continue;
        auto s=survey(land,key,false);
        if (std::none_of(s.settlements.begin(),s.settlements.end(),[](auto& t){return t.population>=60000;})) continue;
        std::vector<Airfield> fields;
        regularFields(land,s,fields);
        if (std::none_of(fields.begin(),fields.end(),[](auto& a){return !a.military;})) continue;
        if (campaignBases(land,s,fields,runway)) return key;
    }
    return {};
}


// Atlas queries, overlapping district windows and live play must agree.
// Cache the search per worker, never the active player's coordinates.
static Key startKey(const terrain::Island& land) {
    struct Choice { std::uint64_t seed; bool dry,wet; Key key; };
    thread_local std::vector<Choice> choices;
    for (auto& c:choices)
        if (c.seed==land.seed() && c.dry==land.desert() && c.wet==land.jungle()) return c.key;
    if (choices.size()>=18) choices.clear();
    return choices.emplace_back(Choice{land.seed(),land.desert(),land.jungle(),findStart(land)}).key;
}

RegionFrame startingWindow(RegionFrame f) { return window(f,startKey(terrainBase(f))); }

void surveyFields(const terrain::Island& land,Sketch& s,std::vector<Airfield>& fields) {
    regularFields(land,s,fields);
    if (!s.settlements.empty() && s.key==startKey(land)) campaignBases(land,s,fields,runway);
}

std::vector<Sketch> windowSurvey(const terrain::Island& land,const RegionFrame& frame,std::vector<Airfield>& fields,
                                 const Continent* continent) {
    std::vector<Sketch> result;
    result.reserve(9);
    const auto lo=first(frame),hi=last(frame);
    for (int y=lo.y;y<=hi.y;++y) for (int x=lo.x;x<=hi.x;++x) {
        if (continent && continent->matches(frame)) {
            if (const auto prior=continent->lookup({x,y})) {
                prior->append(result,fields);
                continue;
            }
        }
        auto& s=result.emplace_back(survey(land,{x,y}));
        surveyFields(land,s,fields);
    }
    return result;
}

Continent::Continent(RegionFrame frame): frame_(frame),
    plains_(std::make_shared<const Plains>(terrainBase(frame))),worker_([this](std::stop_token stop) {
#if defined(__APPLE__)
    pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0);
#endif
    const auto land=terrainBase(frame_);
    const auto start=regionOf(frame_.province);
    constexpr int extent=(radius+regionSide/2)/regionSide;
    for (int ring=0;ring<=2*extent;++ring) {
        for (int z=-ring;z<=ring;++z) for (int x=-ring;x<=ring;++x) {
            if (std::max(std::abs(x),std::abs(z))!=ring) continue;
            const auto group=(start+Key(x,z))*regionSide;
            for (int j=-regionSide/2;j<=regionSide/2;++j) for (int i=-regionSide/2;i<=regionSide/2;++i) {
                if (stop.stop_requested()) return;
                const auto k=group+Key(i,j);
                if (!valid(k)) continue;
                auto entry=std::make_shared<Entry>();
                entry->area=survey(land,k);
                surveyFields(land,entry->area,entry->fields);
                std::lock_guard guard(mutex_);
                data_[index(k)]=std::move(entry);
                count_.fetch_add(1,std::memory_order_relaxed);
            }
        }
    }
}) {}

RegionFrame startingArea(RegionFrame f) {
    f=startingWindow(f);
    const auto area=survey(terrainBase(f),f.province,false);
    const auto& cities=area.settlements;
    const auto city=std::max_element(cities.begin(),cities.end(),
        [](const auto& a,const auto& b){return a.population<b.population;});
    return around(f,city==cities.end() ? centre(f.province) : city->centre);
}

}

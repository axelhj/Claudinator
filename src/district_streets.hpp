#pragma once

#include "block_division.hpp"
#include "district_groups.hpp"
#include "district_courts.hpp"
#include "street_setback.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace town::blocks {

struct Station {
    glm::dvec2 p{};
    double height=0.;
    int owner=0;
    int across=0,down=0;
};

struct Survey {
    const Plan& plan;
    const StreetSetback& setback;
    const MetroPark* park;
    const glm::dvec2 origin;
    const std::vector<Neighbourhood>& hoods;

    bool clear(glm::dvec2 p) const {
        return !plan.onAirfield(p,28.) && !plan.onHarbour(p,28.) && !plan.nearRail(p,23.) &&
               !plan.waterReserved(p,21.) && plan.island().shore(p)>85.;
    }

    int owner(glm::dvec2 p,int group) const {
        const auto d=p-origin;
        if (std::min(d.x,d.y)<24. || std::max(d.x,d.y)>kLayoutSize-24.) return 0;
        int result=0;
        double inside=405.*405.,outside=1e12;
        for (int i=1;i<int(hoods.size());++i) {
            const auto v=p-hoods[i].centre;
            const double rr=glm::dot(v,v);
            if (hoods[i].districtGroup!=group) outside=std::min(outside,rr);
            else if (rr<inside) inside=rr,result=i;
        }
        if (!result || std::sqrt(outside)<std::sqrt(inside)+57.) return 0;
        return result;
    }

    int route(const Station& a,const Station& b,int group,double corridor) const {
        if (!a.owner || !b.owner) return 0;
        const double length=glm::distance(a.p,b.p);
        if (length<42. || std::abs(a.height-b.height)>.125*length) return 0;
        const int id=owner((a.p+b.p)*.5,group);
        if (!id || !setback.clear(a.p,b.p,corridor,park)) return 0;
        const int samples=int(std::ceil(length/18.));
        double prev=a.height;
        for (int i=1;i<=samples;++i) {
            const auto p=glm::mix(a.p,b.p,double(i)/samples);
            if (i<samples && !clear(p)) return 0;
            const double y=i<samples ? plan.island().ground(p) : b.height;
            if (std::abs(y-prev)*samples>.14*length) return 0;
            prev=y;
        }
        return id;
    }
};

struct Section {
    float pitchX, pitchY;
    double width,sidewalk;
    double verge() const { return width*.5+sidewalk; }
};

inline Section section(District use,const Group& group) {
    if (group.historic) return {65,65,5.3,1.45};
    switch (use) {
        case District::Industrial: return {173,144,11.,1.85};
        case District::Commercial: return {132,109,10.5,2.85};
        case District::Suburb: return {127,87,7.3,1.95};
        case District::Upscale: return {145,108,7.8,2.4};
        case District::InnerResidential: return {97,75,7.1,2.5};
        default: return {109,83,8.5,2.75};
    }
}

struct Lattice {
    std::vector<Station> nodes;
    int width=0,height=0;

    struct Link {
        int start, end, owner;
        std::optional<glm::dvec2> turn;
        bool scattered=false;
    };
    std::vector<Link> links;
    std::vector<Plot> mergedLots;

    static bool collector(int row,int rows) { return (row-rows/2)%4==0; }

    void vary(const Group& g,const Survey& survey,Section style,int group) {
        std::vector<int> cells;
        std::vector<bool> open(nodes.size()),junction(nodes.size());
        for (int j=0;j+1<height;++j) for (int i=0;i+1<width;++i) {
            const int k=j*width+i;
            if (nodes[k].across && nodes[k].down && nodes[k+1].down && nodes[k+width].across) {
                cells.push_back(k);
                open[k]=true;
            }
        }
        Rng random(rng::hash(g.seed,0xC17B));
        const int count=int(cells.size());
        for (int i=count-1;i>0;--i) std::swap(cells[i],cells[random.below(i+1)]);

        // Only remove dividers between two enclosed blocks. Their perimeter
        // still connects both endpoints, even at the edge of a hillside.
        int pending=0;
        const int merges=(count+8)/16, bends=(count-merges+10)/20;
        for (bool bend:{false,true}) {
            int left=bend ? bends : merges;
            for (int k:cells) {
                if (!left) break;
                if (!open[k]) continue;
                const bool horizontal=random.chance(.5f);
                for (bool along:{horizontal,!horizontal}) {
                    const int stride=along ? 1 : width, next=k+(along ? width : 1);
                    if (!open[next] || collector(along ? next/width : next%width,along ? height : width)) continue;
                    auto& edge=along ? nodes[next].across : nodes[next].down;
                    const int end=next+stride;
                    const auto a=nodes[next].p,b=nodes[end].p;
                    const auto axis=glm::normalize(b-a);
                    const glm::dvec2 side(-axis.y,axis.x);
                    if (bend) {
                        const auto offset=std::min(24.,glm::distance(a,b)*.19);
                        auto p=(a+b)*.5+side*(random.chance(.5f) ? offset : -offset);
                        const double minimum=g.borough ? 70. : 42.;
                        const auto clear=[&](glm::dvec2 at) {
                            if (std::min(glm::distance(at,a),glm::distance(at,b))<=minimum || !survey.clear(at)) return false;
                            const Station elbow{at,survey.plan.island().ground(at),survey.owner(at,group)};
                            return survey.route(nodes[next],elbow,group,style.verge()) &&
                                   survey.route(elbow,nodes[end],group,style.verge());
                        };
                        if (!clear(p)) continue;
                        const auto seed=rng::hash(g.seed,0xA177,next,end);
                        bool scattered=false;
                        pending+=freeCorners(seed);
                        if (pending) {
                            Rng draw(seed);
                            const auto span=std::min(glm::distance(nodes[k].p,a),glm::distance(nodes[next+(next-k)].p,a));
                            const auto extent=std::min(span*.31,offset*1.6);
                            for (int attempt=0;attempt<32 && !scattered;++attempt) {
                                const double run=draw.uniform(.32f,.68f);
                                const double shift=draw.uniform(10.5f,float(std::max(extent,10.6)));
                                const auto at=glm::mix(a,b,run)+side*(draw.chance(.5f) ? shift : -shift);
                                if (clear(at)) { p=at; scattered=true; --pending; }
                            }
                        }
                        links.push_back({next,end,edge,p,scattered});
                    } else {
                        const bool reverse=random.chance(.5f);
                        const int anchor=reverse ? end : next;
                        const int cross=along ? width : 1;
                        const auto across=nodes[anchor+cross].p-nodes[anchor-cross].p;
                        Plot lot;
                        lot.hood=nodes[anchor].owner;
                        lot.size={random.uniform(49.f,68.f),std::min(45.,glm::distance(a,b)*.54)};
                        lot.seed=rng::hash(g.seed,0xC17C,next,end);
                        lot.verge=1.6f;
                        faceStreet(lot,nodes[anchor].p,reverse ? a : b,across,style.verge());
                        const auto& hood=survey.hoods[lot.hood];
                        lot.zone=hood.inCentre(lot.centre,kCentreFringe) ? grid::Zone::Downtown : hood.zone;
                        mergedLots.push_back(lot);
                    }
                    edge=0;
                    open[k]=open[next]=false;
                    --left;
                    break;
                }
            }
        }

        // A bent divider creates two pentagons. A diagonal creates two
        // triangles and adds one block to the denominator of the 1:5 target.
        int left=(count-int(mergedLots.size())-10*int(links.size())+4)/9;
        for (int k:cells) {
            if (left<=0) break;
            if (!open[k]) continue;
            const bool flip=random.chance(.5f);
            for (bool reverse:{flip,!flip}) {
                const int start=k+int(reverse),end=k+width+int(!reverse);
                if (junction[start] || junction[end]) continue;
                const auto& a=nodes[start];
                const auto& b=nodes[end];
                if (!diagonalFits(a.p,b.p,nodes[k+int(!reverse)].p,nodes[k+width+int(reverse)].p)) continue;
                const int owner=survey.route(a,b,group,style.verge());
                if (!owner) continue;
                const auto p=freeDivider(rng::hash(g.seed,0xA178,start,end),a.p,b.p,
                    nodes[k+int(!reverse)].p,nodes[k+width+int(reverse)].p,g.borough ? 70. : 42.,pending,
                    [&](auto at) {
                        if (!survey.clear(at)) return false;
                        const Station elbow{at,survey.plan.island().ground(at),survey.owner(at,group)};
                        return survey.route(a,elbow,group,style.verge()) && survey.route(elbow,b,group,style.verge());
                    });
                links.push_back({start,end,owner,p,p.has_value()});
                junction[start]=junction[end]=true;
                --left;
                break;
            }
        }
    }

    static std::vector<double> lines(double minimum,double maximum,float pitch,Rng& r) {
        const auto step=[&] { return pitch*r.uniform(.73f,1.31f); };
        std::vector<double> result;
        for (double y=0.;y>=minimum;y-=step()) result.push_back(y);
        std::reverse(result.begin(),result.end());
        for (double y=step();y<=maximum;y+=step()) result.push_back(y);
        return result;
    }

    // Shift one intersection at a time. Moving the shared end of two
    // equal spans by a sixth makes the longer one 1.4 times its neighbour.
    // Keep room for approaches, especially in the tight historic grid.
    static double displace(const std::vector<double>& lines,int i,Rng& rng,double minimum) {
        if (!i || i+1==int(lines.size()) || !rng.chance(.62f)) return 0.;
        const double a=lines[i]-lines[i-1],b=lines[i+1]-lines[i];
        const double room=std::min({(a+b)/12.,(a-minimum)*.5,(b-minimum)*.5});
        if (room<=0.) return 0.;
        return (rng.chance(.5f) ? 1. : -1.)*room*rng.uniform(.36f,1.f);
    }

    Lattice(const Group& g,const Survey& survey,const Section style,int group) {
        Rng r(rng::hash(g.seed,0xF479));
        const auto u=glm::dvec2(std::cos(g.angle),std::sin(g.angle)),v=glm::dvec2(-u.y,u.x);
        glm::dvec2 lo(0.),hi(0.);
        eachSlot(g.slots,[&](int i) {
            const auto d=survey.origin+kPitch*glm::dvec2(i%kSide+.5,i/kSide+.5)-g.centre;
            const glm::dvec2 local{glm::dot(d,u),glm::dot(d,v)};
            lo=glm::min(lo,local-408.);hi=glm::max(hi,local+408.);
        });
        auto x=lines(lo.x,hi.x,style.pitchX,r);
        auto y=lines(lo.y,hi.y,style.pitchY,r);
        if (g.uniform) {
            x.resize(kGridCount);
            y.resize(kGridCount);
            for (int i=0;i<kGridCount;++i) x[i]=y[i]=(i+.5)*kGridPitch-.5*kLayoutSize;
        } else if (g.borough) {
            const double pitch=(.5*kPitch*std::popcount(g.slots)-184.)/16.;
            x.resize(17); y.resize(8);
            for (int i=0;i<17;++i) x[i]=(i-8)*pitch+r.uniform(-4.f,4.f);
            for (int j=0;j<8;++j) y[j]=(j-3.5)*117.+r.uniform(-5.f,5.f);
        } else if (g.largeQuarter()) {
            x.resize(15);y.resize(15);
            for (int i=0;i<15;++i) {
                x[i]=(i-7)*64.+r.uniform(-3.f,3.f);
                y[i]=(i-7)*64.+r.uniform(-3.f,3.f);
            }
        }
        width=int(x.size());height=int(y.size());
        const auto wave=r.uniform(0.f,6.28f);
        const double shift=g.uniform ? 0. : g.historic ? 12. : r.uniform(8.f,33.f);
        const double period=g.historic ? 142. : r.uniform(240.f,426.f);
        const int kink=g.borough ? 4+int(r.below(9)) : 0;
        Rng corners(rng::hash(g.seed,0xC076));
        nodes.resize(width*height);
        for (int j=0;j<height;++j) for (int i=0;i<width;++i) {
            double dx=shift*std::sin(y[j]/period+wave),dz=shift*std::cos(x[i]/period-wave);
            if (g.borough) {
                const double bend=std::max(0.,1.-std::abs(i-kink)*.5);
                dz+=bend*(j<4 ? -29. : 17.);
                dx+=std::max(0.,1.-std::abs(j-3)*.5)*(i<5 ? 29. : -13.);
            }
            // Through collectors keep their alignment. Side streets need
            // not share the same displacement along an entire row.
            const double minimum=g.largeQuarter() ? 52.5 : 43.;
            if (!g.uniform && !collector(i,width)) dx+=displace(x,i,corners,minimum);
            if (!g.uniform && !collector(j,height)) dz+=displace(y,j,corners,minimum);
            // The broad grid already has a lateral jog. Leave a full
            // frontage when the next corner would also shift towards it.
            if (g.borough && i>0) {
                const auto previous=nodes[j*width+i-1].p;
                dx=std::max(dx,glm::dot(previous-g.centre,u)+70.5-x[i]);
            }
            auto& current=nodes[j*width+i];
            current.p=g.centre+(x[i]+dx)*u+(y[j]+dz)*v;
            current.owner=survey.owner(current.p,group);
            if (!current.owner) continue;
            if (!survey.clear(current.p)) { current.owner=0;continue; }
            current.height=survey.plan.island().ground(current.p);
        }
        for (int j=0;j<height;++j) for (int i=0;i<width;++i) {
            const int index=j*width+i;
            auto& here=nodes[index];
            if (i+1<width) here.across=survey.route(here,nodes[index+1],group,style.verge());
            if (j+1<height) here.down=survey.route(here,nodes[index+width],group,style.verge());
        }
        prune();
        if (!g.uniform && !g.largeQuarter()) vary(g,survey,style,group);
    }

    void prune() {
        bool changed;
        do {
            changed=false;
            for (int j=0;j<height;++j) for (int i=0;i<width;++i) {
                const int k=j*width+i;
                int* edge=nullptr;
                int degree=0;
                auto add=[&](int& road) { if (road) ++degree,edge=&road; };
                add(nodes[k].across);
                add(nodes[k].down);
                if (i) add(nodes[k-1].across);
                if (j) add(nodes[k-width].down);
                if (degree==1) *edge=0,changed=true;
            }
        } while (changed);
    }

    std::vector<Road> streets(Section style,int town) const {
        std::vector<Road> out;
        for (bool along:{true,false}) {
            const int rows=along ? height : width, columns=along ? width : height;
            for (int row=0;row<rows;++row) {
                const bool main=collector(row,rows);
                const auto kind=main ? RoadKind::Collector : RoadKind::Street;
                int previous=0;
                for (int col=0;col+1<columns;++col) {
                    const int j=along ? row*width+col : col*width+row;
                    const auto& a=nodes[j];
                    const int owner=along ? a.across : a.down;
                    if (owner && owner!=previous)
                        out.push_back({kind,style.width,style.sidewalk,owner,false,{a.p},0,town});
                    if (owner) out.back().pts.push_back(nodes[j+(along?1:width)].p);
                    previous=owner;
                }
            }
        }
        for (const auto& link:links) {
            Road street{RoadKind::Street,style.width,style.sidewalk,link.owner,false,{nodes[link.start].p},0,town};
            if (link.turn) street.pts.push_back(*link.turn);
            street.pts.push_back(nodes[link.end].p);
            out.push_back(std::move(street));
        }
        return out;
    }
};

inline auto design(const Plan& plan,LayoutTile& tile,const Metro& city,std::uint64_t salt,
                   const StreetSetback& setback,const MetroPark* park) {
    auto& hoods=tile.hoods;
    std::vector<std::vector<Road>> roads(hoods.size());
    if (!plan.island().planetary() || plan.island().jungle() || hoods.size()<3) return roads;
    const auto original=hoods;
    const Groups survey(tile.cell,hoods,tile.use,layoutAt(city.centre)==tile.cell,salt,city.areas.empty());
    const Survey checks{plan,setback,park,survey.origin,hoods};
    for (const auto& g:survey.groups) {
        const auto style=section(tile.use,g);
        const int group=hoods[survey.owners[std::countr_zero(g.slots)]].districtGroup;
        const Lattice grid(g,checks,style,group);
        tile.mergedLots.insert(tile.mergedLots.end(),grid.mergedLots.begin(),grid.mergedLots.end());
        auto streets=grid.streets(style,city.town);
        for (auto& road:streets) roads[road.hood].push_back(std::move(road));
    }
    for (std::size_t i=1;i<hoods.size();++i) {
        if (roads[i].empty()) {
            hoods[i]=original[i];
            court(checks,tile,int(i),roads[i]);
        } else std::stable_partition(roads[i].begin(),roads[i].end(),[](const auto& r) {
            return r.kind==RoadKind::Collector;
        });
    }
    return roads;
}

}

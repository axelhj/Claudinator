#pragma once

#include "gen/armoury.hpp"
#include "gen/cell.hpp"
#include "gen/backlane.hpp"
#include "gen/parcel_canvas.hpp"
#include "gen/parcel_bend.hpp"
#include "gen/mews.hpp"
#include "plan.hpp"

#include <optional>
#include <string_view>

namespace views::districts {

struct ParcelView {
    glm::dvec2 from,to;
    double height,aim;
    float fov;
};

// A street-level shot needs sight of both sides of the point. Keep the
// view inside the actual road opening, including on oblique cross streets.
inline bool sightline(const town::LayoutTile& tile,const town::Plot& subject,
                      glm::dvec2 from,glm::dvec2 to) {
    for (const auto& p:tile.plots) {
        if (&p==&subject || p.park || p.square || p.parking==town::ParkingUse::Surface) continue;
        const double radius=.5*glm::length(p.size)+1.4;
        if (town::segmentDistance(p.centre,from,to)>radius) continue;
        const auto shape=p.boundary();
        for (int k=0;k<=20;++k)
            if (shape.contains(glm::mix(from,to,k*.05),-1.08)) return false;
    }
    return true;
}

inline std::optional<ParcelView> mews(const town::Plan& plan) {
    std::optional<ParcelView> view;
    double best=-1e9;
    constexpr int n=town::kCellsPerLayoutSide;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        for (int z=0;z<n;++z) for (int x=0;x<n;++x) {
            const grid::CellCoord cell{tile->cell.x*n+x,tile->cell.y*n+z};
            const auto o=grid::cellOrigin(cell);
            const auto sites=gen::planCell(plan,cell);
            gen::mews::each(sites,[&](const auto& a,const auto& b,const gen::mews::Path& path) {
                const double span=path.last-path.first;
                const double width=path.half.x+path.half.y;
                const double score=span-std::abs(4.4-width)*3.-std::abs(a.base-b.base)*1.5;
                if (score<=best) return;
                const auto eye=o+glm::dvec2(path.at(path.first+.16f)-path.across*.143f);
                const auto aim=o+glm::dvec2(path.at(path.last-.54f)+path.across*.55f);
                view=ParcelView{eye,aim,plan.island().ground(eye)+1.77,a.base+3.46,74.f};
                best=score;
            });
        }
        if (best>15.) break;
    }
    return view;
}

inline std::optional<ParcelView> winding(const town::Plan& plan,bool aerial,bool pinch=false) {
    std::optional<ParcelView> view;
    double best=-1e9;
    int seen=0;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        for (std::size_t i=0;i<tile->plots.size();++i) {
            const auto& lot=tile->plots[i];
            if (lot.outline.shape!=town::Profile::Court || !lot.outline.winding()) continue;
            const auto cell=grid::cellAt(lot.centre.x,lot.centre.y);
            const auto sites=gen::planCell(plan,cell);
            for (std::size_t j=0;j+1<sites.size();++j) {
                const auto& a=sites[j];
                const auto& b=sites[j+1];
                if (a.plot!=-int(i)-2 || !a.outline.curved() ||
                    b.outline.shape!=town::Profile::RearWing || a.plot!=b.plot) continue;
                const auto width=gen::parcel::alleyWidth(a.outline);
                if (pinch && width>1.1f) continue;
                ++seen;
                const gen::parcel::Bend bend(a,b);
                const auto half=bend.rows[0].centre().x;
                const auto z=bend.rows[2].centre().y;
                const double grade=std::abs(a.base-b.base);
                const double score=3.*std::abs(bend.middle(half)-z)-2.4*grade-
                    3.*std::abs(width-(pinch ? 1.06 : 2.42))-.31*std::abs(half-10.)-
                    .37*std::abs(int(a.rowFloors)-4);
                if (score<=best) continue;
                const auto q=[&](double x,double y) { return lot.centre+lot.right()*x+lot.front*y; };
                const auto h=gen::facadeHeight(a.model().office.facade);
                if (aerial) {
                    const auto from=q(half*.24,z+1.26);
                    view=ParcelView{from,q(0,z),a.base+h+37.,a.base+5.,53.f};
                } else {
                    const float x=half*(pinch ? .702f : .875f);
                    const auto from=q(x,bend.middle(x));
                    const auto at=q((pinch ? -.05 : -.21)*half,z);
                    view=ParcelView{from,at,plan.island().ground(from)+1.71,
                                    plan.island().ground(at)+(pinch ? 1.82 : 2.66),pinch ? 79.f : 73.f};
                }
                best=score;
            }
        }
        if (seen>(pinch ? 2 : 14) && view) break;
    }
    return view;
}

inline std::optional<ParcelView> gap(const town::Plan& plan,bool edge,bool aerial) {
    using namespace gen::backlane;
    std::optional<ParcelView> view;
    double best=-1e9;
    constexpr int n=town::kCellsPerLayoutSide;
    int seen=0;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        for (int z=0;z<n;++z) for (int x=0;x<n;++x) {
            const grid::CellCoord cell{tile->cell.x*n+x,tile->cell.y*n+z};
            const auto o=grid::cellOrigin(cell);
            const auto sites=gen::planCell(plan,cell);
            if (sites.empty()) continue;
            const auto compare=[&](grid::CellCoord other,const auto& near) {
                for (const auto& a:sites) {
                    if (!urban(a)) continue;
                    const Site first(a,o);
                    for (const auto& b:near) {
                        if (a.seed==b.seed || !urban(b)) continue;
                        const Site second(b,grid::cellOrigin(other));
                        between(first,second,[&](const Gap& lane) {
                            if (std::min(lane.width0,lane.width1)<1.07) return;
                            const double score=lane.length-4.*std::abs(lane.width(.5)-2.15)-2.*std::abs(a.base-b.base);
                            if (score<=best) return;
                            const auto eye=lane.at(.065,.48),aim=lane.at(.84,.55);
                            const auto mid=lane.at(.5,.5);
                            const double ground=plan.island().ground(eye);
                            if (aerial) view=ParcelView{mid-(aim-eye)*.28,mid,ground+53.,ground,54.f};
                            else view=ParcelView{eye,aim,ground+1.66,plan.island().ground(aim)+1.98,76.f};
                            best=score;
                        });
                    }
                }
            };
            if (!edge) compare(cell,sites);
            else for (const auto d:{grid::CellCoord{1,0},grid::CellCoord{0,1}}) {
                const grid::CellCoord other{cell.x+d.x,cell.z+d.z};
                compare(other,gen::planCell(plan,other));
            }
        }
        if (best>15. || (++seen>3 && view)) break;
    }
    return view;
}

inline std::optional<ParcelView> parcel(const town::Plan& plan,std::string_view name) {
    if (name=="district-gap" || name=="district-edge" || name=="district-gap-air")
        return gap(plan,name=="district-edge",name=="district-gap-air");
    if (name=="district-wynd" || name=="district-crook" || name=="district-pinch")
        return winding(plan,name=="district-wynd",name=="district-pinch");
    if (name=="district-mews") return plan.frame().jungle() ? std::nullopt : mews(plan);
    using town::Profile;
    const bool shade=name=="district-shade",seven=name=="district-seven";
    const bool flatiron=name=="district-flatiron",alley=name=="district-alley" || shade;
    const bool pair=alley || name=="district-parcel";
    const auto kind=pair ? Profile::Court : name=="district-triangle" ? Profile::Triangle :
                    name=="district-skew" ? Profile::Skew : name=="district-pentagon" || seven ? Profile::Bevel :
                    Profile::Box;
    if (!flatiron && kind==Profile::Box) return {};
    std::optional<ParcelView> view;
    double best=-1e9;
    constexpr glm::dvec2 light(.45,.3);
    int searched=0;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        for (std::size_t i=0;i<tile->plots.size();++i) {
            const auto& lot=tile->plots[i];
            const auto shape=lot.outline.shape;
            const bool wedge=shape==Profile::Triangle;
            if (flatiron ? !wedge && !lot.outline.frontCut() : shape!=kind) continue;
            if (kind==Profile::Bevel && lot.outline.sides()!=(seven ? 7 : 5)) continue;
            const auto cell=grid::cellAt(lot.centre.x,lot.centre.y);
            const auto sites=gen::planCell(plan,cell);
            const auto it=std::find_if(sites.begin(),sites.end(),[&](const auto& b){return b.plot==-int(i)-2;});
            if (it==sites.end()) continue;
            const auto& b=*it;
            const auto centre=grid::cellOrigin(cell)+glm::dvec2(b.centre);
            const auto axis=lot.front,right=lot.right();
            const auto size=glm::dvec2(b.footprint.size());
            const double h=gen::facadeHeight(b.model().office.facade);
            const double level=b.base;
            const auto q=[&](glm::vec2 s) { return centre+right*double(s.x)+axis*double(s.y); };
            const auto ring=b.outline.ring(b.footprint.min,b.footprint.max);
            if (pair) {
                if (b.outline.shape!=Profile::StreetWing || b.outline.curved() || it+1==sites.end()) continue;
                if (shade && !gen::parcel::alley::shaded(b,plan.island().desert())) continue;
                const auto& rear=*(it+1);
                const double width=b.footprint.min.y+rear.footprint.min.y;
                const double gap=.5*(b.footprint.min.y-rear.footprint.min.y);
                const auto at=centre+axis*gap;
                const double rise=std::abs(rear.base-b.base);
                if (alley) {
                    const double score=size.x+.75*h-2.8*rise-3.*std::abs(width-4.)-
                                       (gen::armoury::fits(b) ? 18. : 0.);
                    if (score<=best) continue;
                    const auto side=shade ? (rng::hash(b.seed,0xCAC4)%2 ? right : -right) :
                                    glm::dot(right,light)>.0 ? -right : right;
                    const auto from=at-side*(size.x*.46)+axis*(width*.098);
                    const auto to=at+side*(size.x*.27)-axis*.72;
                    view=ParcelView{from,to,plan.island().ground(from)+1.76,level+(shade ? 5.2 : 3.75),68.f};
                    best=score;
                } else {
                    const double score=size.x+width*2.7-std::abs(h-17.)-rise;
                    if (score<=best) continue;
                    const auto from=at+right*12.7+axis*5.25;
                    view=ParcelView{from,at,level+h+35.5,level+.53*h,52.f};
                    best=score;
                }
                continue;
            }
            const auto side=(wedge ? b.outline.tilt>=16 : b.outline.tilt<16) ? right : -right;
            const auto diagonal=glm::normalize(side+axis);
            const double bevel=std::abs(double(b.outline.tilt)-15.5)/15.5;
            if (flatiron) {
                const auto feature=wedge ? q(ring[2]) :
                                   q(.5f*(b.outline.tilt<16 ? ring[1]+ring[2] : ring[4]+ring[0]));
                const auto direction=wedge ? -axis : diagonal;
                const double score=(wedge ? 40. : 0.)+glm::dot(direction,light)*12.+
                                   .32*size.x-std::abs(h-20.);
                if (score<=best) continue;
                const auto from=wedge ? feature-axis*24.8+side*3.24 : feature+side*10.4+axis*12.4;
                if (!sightline(*tile,lot,from,feature)) continue;
                const auto at=wedge ? feature+axis*2.5 : feature-side*1.12;
                view=ParcelView{from,at,plan.island().ground(from)+1.93,level+h*.415,wedge ? 54.f : 59.f};
                best=score;
                continue;
            }
            if (seven) {
                const auto span=std::max(size.x,size.y);
                const auto direction=glm::normalize(side-.84*axis);
                const auto at=centre+(side-axis)*(.154*span);
                const auto from=at+direction*(span*1.03);
                const double score=glm::dot(direction,light)*12.+.47*span-std::abs(h-20.);
                if (score<=best || !sightline(*tile,lot,from,at)) continue;
                view=ParcelView{from,at,level+h+.941*span,level+h*.526,53.f};
                best=score;
                continue;
            }
            const bool front=b.outline.frontCut();
            const auto direction=wedge ? glm::normalize(side-1.32*axis) :
                                 glm::normalize(side+axis*(front ? .84 : -.44));
            const double sizeScore=std::min(size.x,25.)+.3*std::min(size.y,24.);
            const double score=sizeScore+glm::dot(direction,light)*10.+7.*bevel+
                               (front ? 9. : 0.)-.77*std::abs(h-20.);
            if (score<=best) continue;
            const auto span=std::max(size.x,size.y);
            const auto from=centre+direction*(span*.835+3.45);
            const auto at=wedge ? centre+axis*(.12*size.y) : centre;
            view=ParcelView{from,at,level+h+.75*span,level+h*.58,57.f};
            best=score;
        }
        if (++searched>=4 && view && (!flatiron || best>30.)) break;
    }
    return view;
}

}

#include "gen/junction_layout.hpp"
#include "gen/junction_plane.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace gen::roadparts {
namespace {

struct Segment {
    std::size_t road;
    glm::dvec2 a, d, low, high;
    double length, station;
    bool front, back;

    bool terminal(double t) const {
        return (front && t < .025) || (back && t > length - .025);
    }
};

double cross(glm::dvec2 a, glm::dvec2 b) { return a.x*b.y-a.y*b.x; }

struct Crossing {
    double s,t;
    bool shared;
};

// Do the intersection in cell-local doubles. Some connections are a
// T on an unsplit segment, others are two ends or a true X crossing.
std::optional<Crossing> intersection(const Segment& a,const Segment& b) {
    constexpr double eps=.015;
    const auto d=b.a-a.a;
    const double sine=cross(a.d,b.d);
    if (std::abs(sine)>1.e-6) {
        const double s=cross(d,b.d)/sine,t=cross(d,a.d)/sine;
        if (s>=-eps && s<=a.length+eps && t>=-eps && t<=b.length+eps) {
            const bool endA=s<eps || s>a.length-eps,endB=t<eps || t>b.length-eps;
            return Crossing{std::clamp(s,0.,a.length),std::clamp(t,0.,b.length),endA && endB};
        }
    }
    // A very acute merge can miss the mathematical intersection by
    // centimetres even when both road generators use the same node key.
    for (double s:{0.,a.length}) {
        const double t=std::clamp(glm::dot(a.d*s-d,b.d),0.,b.length);
        if (glm::length(a.d*s-d-b.d*t)<=eps) return Crossing{s,t,t<eps || t>b.length-eps};
    }
    for (double t:{0.,b.length}) {
        const double s=std::clamp(glm::dot(b.d*t+d,a.d),0.,a.length);
        if (glm::length(b.d*t+d-a.d*s)<=eps) return Crossing{s,t,s<eps || s>a.length-eps};
    }
    return {};
}

// Stable ordering when the two cells enumerate the same roads differently.
// Do not use pointers or insertion order to decide who owns the pavement.
auto priority(const town::Road& r,bool through) {
    const auto a=r.pts.front(),b=r.pts.back();
    // A wide, streamed side street may end on a narrower graded
    // avenue. The through surface already carries continuous levels.
    return std::tuple{!r.dirt,r.kind==RoadKind::Highway,!r.slip,bool(r.grade),through,
                      r.width,r.layer,a.x,a.y,b.x,b.y,r.pts.size()};
}

bool separated(const Near& near,const town::Road& road,double station) {
    const auto* deck=near.deckOf(&road,station,station);
    // The start of fill is a perfectly valid connection. An interior
    // bridge crossing never inherits the level of the street below.
    return deck && station>deck->s0+.1 && station<deck->s1-.1;
}

// Two roads can share a strip of pavement for a long distance without
// sharing a node. Clip the longitudinal interval against both ribbons and
// the local cell halo. A multi-kilometre leg costs only a few local samples.
void alongside(const Near& near,std::vector<PavementRange>& ranges,const Segment& a,const Segment& b) {
    const auto& ra=*ranges[a.road].road;
    const auto& rb=*ranges[b.road].road;
    const double cosine=glm::dot(a.d,b.d);
    if (std::abs(cosine)<.91 || ra.dirt || rb.dirt || ra.sidewalk || rb.sidewalk ||
        ra.slip || rb.slip || ra.kind==RoadKind::Highway || rb.kind==RoadKind::Highway) return;
    const double width=.5*(ra.width+rb.width);
    if (width>12.) return;
    const auto d=a.a-b.a;
    double start=0.,end=a.length;
    const auto clip=[&](double value,double rate,double low,double high) {
        if (std::abs(rate)<1.e-9) return value>=low && value<=high;
        const double s=(low-value)/rate,t=(high-value)/rate;
        start=std::max(start,std::min(s,t));
        end=std::min(end,std::max(s,t));
        return end>start;
    };
    if (!clip(glm::dot(d,b.d),cosine,0.,b.length) ||
        !clip(cross(d,b.d),cross(a.d,b.d),.005-width,width-.005) ||
        !clip(a.a.x,a.d.x,-35.,grid::kCellSize+35.) || !clip(a.a.y,a.d.y,-35.,grid::kCellSize+35.)) return;
    // A real junction nearby already chose the owner. Never cut the
    // counterpart out from under that patch or trim a bridge approach.
    // Test the full roads only for actual overlaps. A diverging branch
    // must keep giving way to the through road beyond its first segment.
    const auto endsOn=[](const town::Road& r,const town::Road& through) {
        for (std::size_t k=1;k<through.pts.size();++k) {
            const auto p=through.pts[k-1],q=through.pts[k];
            if (town::segmentDistance(r.pts.front(),p,q)<.015 || town::segmentDistance(r.pts.back(),p,q)<.015)
                return true;
        }
        return false;
    };
    const bool retain=priority(ra,!endsOn(ra,rb))>priority(rb,!endsOn(rb,ra));
    const auto firstId=retain ? a.road : b.road,secondId=retain ? b.road : a.road;
    auto& host=ranges[firstId];
    auto& side=ranges[secondId];
    const auto covered=[](const auto& range,std::size_t id,glm::vec2 p) {
        return std::any_of(range.mouths.begin(),range.mouths.end(),[&](const auto& m){
            return m.through==id && glm::distance(m.node,p)<(m.alongside ? 3.f : m.overlap);
        });
    };
    // Anchor samples to the same segment on both sides of a cell border.
    const double first=12.*std::ceil(start/12.);
    for (double s=first-12.;s<end+12.;s+=12.) {
        const double u=std::clamp(s,start,end);
        const double v=glm::dot(d,b.d)+cosine*u;
        const glm::vec2 node(.5*(a.a+u*a.d+b.a+v*b.d));
        const double sa=a.station+u,sb=b.station+v;
        if (!covered(host,secondId,node) && !covered(side,firstId,node) &&
            (!ra.grade || !rb.grade || std::abs(ra.gradeAt(sa)-rb.gradeAt(sb))<.38) &&
            !near.deckOf(&ra,sa-20.,sa+20.) && !near.deckOf(&rb,sb-20.,sb+20.))
            side.mouths.push_back({.through=firstId,.node=node,.overlap=11.f,.blend=7.f,.shared=false,.alongside=true});
    }
}

} // namespace

void JunctionLayout::discover(const Near& near,glm::dvec2 origin,std::span<const TerminalJunction> fans) {
    std::vector<Segment> local;
    for (std::size_t id=0;id<ranges.size();++id) {
        auto& range=ranges[id];
        range.mouths.clear();
        const auto& road=*range.road;
        const auto& pts=road.pts;
        double station=0.;
        for (std::size_t i=1;i<pts.size();++i) {
            const auto a=pts[i-1]-origin,b=pts[i]-origin;
            const auto lo=glm::min(a,b),hi=glm::max(a,b);
            const double len=glm::length(b-a);
            if (len>.001 && std::min(hi.x,hi.y)>=-40. && std::max(lo.x,lo.y)<=grid::kCellSize+40.)
                local.push_back({id,a,(b-a)/len,lo,hi,len,station,i==1,i+1==pts.size()});
            station+=len;
        }
    }
    std::sort(local.begin(),local.end(),[](const auto& a,const auto& b){return a.low.x<b.low.x;});
    for (std::size_t i=0;i<local.size();++i) {
        const auto& a=local[i];
        const auto& ra=*ranges[a.road].road;
        for (std::size_t j=i+1;j<local.size();++j) {
            const auto& b=local[j];
            if (b.low.x>a.high.x+.02) break;
            if (a.road==b.road || b.low.y>a.high.y+.02 || b.high.y<a.low.y-.02) continue;
            const auto hit=intersection(a,b);
            if (!hit) continue;
            const auto node=a.a+a.d*hit->s;
            if (std::min(node.x,node.y)<-40. || std::max(node.x,node.y)>grid::kCellSize+40.) continue;
            if (std::any_of(fans.begin(),fans.end(),[&](const auto& f) {
                return glm::length(f.node-origin-node)<.025;
            })) continue;
            const auto& rb=*ranges[b.road].road;
            if (separated(near,ra,a.station+hit->s) || separated(near,rb,b.station+hit->t)) continue;
            const double sine=std::abs(cross(a.d,b.d));
            if (!hit->shared && sine<.06) continue;
            const bool keepA=priority(ra,!a.terminal(hit->s))>priority(rb,!b.terminal(hit->t));
            const auto through=keepA ? a.road : b.road;
            auto& target=ranges[keepA ? b.road : a.road];
            const double width=.5*(ra.width+rb.width);
            const float overlap=float(std::clamp(width/std::max(.08,sine)+2.,6.,36.));
            const float blend=float(std::clamp(1.25*width,6.,18.));
            const glm::vec2 p(node);
            auto it=std::find_if(target.mouths.begin(),target.mouths.end(),[&](const auto& m){
                return m.through==through && glm::distance(m.node,p)<.04f;
            });
            const bool pass=hit->shared && ((town::mountainRoad(ra) && rb.kind==RoadKind::Arterial) ||
                                             (town::mountainRoad(rb) && ra.kind==RoadKind::Arterial));
            if (it==target.mouths.end()) target.mouths.push_back({through,p,overlap,blend,hit->shared,pass});
            else it->overlap=std::max(it->overlap,overlap);
        }
    }
    for (std::size_t i=0;i<local.size();++i) {
        const auto& a=local[i];
        for (std::size_t j=i+1;j<local.size();++j) {
            const auto& b=local[j];
            if (b.low.x>a.high.x+12.) break;
            if (a.road==b.road || b.low.y>a.high.y+12. || b.high.y<a.low.y-12.) continue;
            const auto& ra=*ranges[a.road].road;
            const auto& rb=*ranges[b.road].road;
            if (priority(ra,true)>priority(rb,true)) alongside(near,ranges,a,b);
            else alongside(near,ranges,b,a);
        }
    }
}

void JunctionLayout::stitch(std::vector<Vertex>& out,const WalkClearance& clearance) const {
    using namespace gen::roadparts::stitch;
    if (ranges.empty()) return;
    const auto levels=planes(*this,clearance);
    const auto crest=[&](auto index){return std::binary_search(crests.begin(),crests.end(),index);};
    if (!levels.back().empty()) for (auto k=cornerFirst;k<ranges.front().first;k+=3) {
        const auto mat=Material(out[k].material);
        if (mat!=Material::Asphalt && mat!=Material::Kerb && mat!=Material::Paving && mat!=Material::Ground) continue;
        const auto lo=WalkClearance::flat(out[k].pos);
        if (std::none_of(levels.back().begin(),levels.back().end(),
                [&](const auto& p){return p.near(lo-16.f,lo+16.f);})) continue;
        for (auto i=k;i<k+3;++i) {
            auto& v=out[i];
            if (mat==Material::Ground && !crest(i)) continue;
            const float lift=mat==Material::Paving || mat==Material::Ground ? kKerbHeight :
                mat==Material::Kerb ? (v.uv.y>.5f ? kKerbHeight : 0.f) : 0.f;
            matchPlane(v,levels.back(),lift);
        }
        finish(out[k],out[k+1],out[k+2],mat==Material::Asphalt || mat==Material::Paving,mat==Material::Asphalt);
    }
    std::vector<Contact> joins;
    std::vector<const Contact*> active;
    std::vector<Face> faces;
    std::size_t written=ranges.front().first,cap=0;
    for (std::size_t id=0;id<ranges.size();++id) {
        const auto& range=ranges[id];
        const auto& patches=levels[id];
        joins.clear();
        for (const auto& m:range.mouths) joins.emplace_back(m,ranges[m.through],clearance);
        for (auto k=range.first;k<range.end;k+=3) {
            const auto preserve=[&] {
                if (written!=k) std::copy_n(out.data()+k,3,out.data()+written);
                written+=3;
            };
            while (cap<clearance.caps.size() && k>=clearance.caps[cap].end) ++cap;
            const bool round=cap<clearance.caps.size() && k>=clearance.caps[cap].first;
            if (joins.empty() && !round && patches.empty()) { preserve(); continue; }

            const auto a=out[k].pos,b=out[k+1].pos,c=out[k+2].pos;
            const auto lo=WalkClearance::flat(glm::min(a,glm::min(b,c)));
            const auto hi=WalkClearance::flat(glm::max(a,glm::max(b,c)));
            const auto low=std::min({a.y,b.y,c.y}),high=std::max({a.y,b.y,c.y});
            active.clear();
            for (const auto& j:joins) if (j.nearby(lo,hi)) active.push_back(&j);
            if (active.empty() && !round && std::none_of(patches.begin(),patches.end(),
                [&](const auto& p){return p.near(lo,hi);})) { preserve(); continue; }
            const auto material=Material(out[k].material);
            const bool paving=material==Material::Asphalt || material==Material::DirtTrack;
            const bool paint=material==Material::TrimPaint;
            // Each country edge line is masked against both sides of
            // the merge. Fit it to the shared plane without shortening
            // it again at the edge of the nominated through surface.
            const bool stripe=paint && range.road->kind!=RoadKind::Highway &&
                range.road->hood<0 && range.road->width>=6. && out[k].color==kWhite.tint;
            const bool top=(paving || paint) && std::abs(out[k].normal.y)>.2f;
            const float lift=paint ? float(kMarkLift) : material==Material::Paving ? kKerbHeight : 0.f;

            // Road pieces retain the same 8 m ownership on either side
            // of a cell boundary. Discard only the overlapped fragments.
            if (round) {
                const auto& end=clearance.caps[cap];
                bool redundant=false;
                for (const auto& other:clearance.caps) {
                    if (other.radius<end.radius || (other.radius==end.radius && other.first>=end.first)) continue;
                    if (glm::distance(end.centre,other.centre)<.01f) { redundant=true; break; }
                }
                if (redundant) continue;
            }
            faces.clear();
            if (top && out[k].normal.y<0.f) faces.push_back({out[k],out[k+2],out[k+1]});
            else faces.push_back({out[k],out[k+1],out[k+2]});
            if (top && round) {
                // Junction caps are infill, never a second road surface
                // over a matching approach or over their own carriageway.
                for (int z=WalkClearance::bin(lo.y);z<=WalkClearance::bin(hi.y);++z)
                    for (int x=WalkClearance::bin(lo.x);x<=WalkClearance::bin(hi.x);++x)
                        for (auto n:clearance.bins[z*WalkClearance::side+x]) {
                            const auto& s=clearance.strips[n];
                            if (s.cap || WalkClearance::bin(std::max(lo.x,s.lo.x))!=x ||
                                WalkClearance::bin(std::max(lo.y,s.lo.y))!=z) continue;
                            cut(faces,s,lo,hi,low,high,1.15f);
                        }
            } else if (top && !stripe) {
                for (const auto* j:active)
                    for (const auto* s:j->pavement) {
                        if (faces.empty()) break;
                        cut(faces,*s,lo,hi,low,high,j->tolerance());
                    }
            }
            for (auto& f:faces) {
                bool changed=faces.size()!=1 || f.size()!=3;
                for (std::size_t i=0;i<f.size();++i) {
                    auto& v=f[i];
                    if (top) coverEdge(v.pos,a,b,c);
                    const bool upperKerb=material==Material::Kerb && v.uv.y>.5f;
                    const bool bank=material==Material::Ground;
                    if (bank ? crest(k+i) : top || upperKerb || v.pos.y>high-.6f) {
                        const float offset=upperKerb || (bank && range.road->sidewalk>0.) ? kKerbHeight : lift;
                        fit(v,active,offset);
                        matchPlane(v,patches,offset);
                    }
                    changed=changed || v.pos!=out[k+i].pos;
                }
                if (!changed) { preserve(); break; }
                for (std::size_t t=2;t<f.size();++t) {
                    Vertex u=f[0],v=f[t-1],w=f[t];
                    if (finish(u,v,w,top,top && material==Material::Asphalt)) out.insert(out.end(),{u,v,w});
                }
            }
        }
    }
    const auto end=ranges.back().end;
    if (written!=end) out.erase(out.begin()+written,out.begin()+end);
}

void JunctionLayout::build(Ctx& c,const Near& near,std::span<const TerminalJunction> fans) {
    if (c.lod || !c.clearance || ranges.size()<2) return;
    discover(near,c.origin,fans);
    stitch(c.m.vertices(),*c.clearance);
    if (c.markings) stitch::wearAtCrossings(c.m.vertices(),*this,*c.clearance);
}

} // namespace gen::roadparts

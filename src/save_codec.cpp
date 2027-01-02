#include "save_data.hpp"

#include <bit>
#include <cmath>
#include <type_traits>

namespace saves {
namespace {

// Stable little-endian fields. Never serialize padding, pointers, Jolt
// handles or an implementation's vector layout.
template<bool reading>
struct Archive {
    Bytes out;
    std::span<const std::uint8_t> in;
    bool ok=true;

    template<class... Ts> void operator()(Ts&... values) { (field(values),...); }

    template<class V> void field(V& v) {
        if (!ok) return;
        using T=std::remove_cv_t<V>;
        if constexpr (std::is_same_v<T,bool> || std::is_enum_v<T>) {
            auto value=static_cast<std::uint8_t>(v);
            field(value);
            if constexpr (reading) {
                if (value>(std::is_same_v<T,bool> ? 1 : int(fire::Stage::Rubble))) ok=false;
                else v=static_cast<T>(value);
            }
        } else if constexpr (std::is_arithmetic_v<T>) {
            static_assert(sizeof(T)==1 || sizeof(T)==4 || sizeof(T)==8);
            std::array<std::uint8_t,sizeof(T)> bytes{};
            if constexpr (reading) {
                if (in.size()<bytes.size()) { ok=false; return; }
                std::copy_n(in.begin(),bytes.size(),bytes.begin());
                in=in.subspan(bytes.size());
                if constexpr (std::endian::native==std::endian::big) std::reverse(bytes.begin(),bytes.end());
                v=std::bit_cast<T>(bytes);
                if constexpr (std::is_floating_point_v<T>) ok=std::isfinite(v);
            } else {
                bytes=std::bit_cast<decltype(bytes)>(v);
                if constexpr (std::endian::native==std::endian::big) std::reverse(bytes.begin(),bytes.end());
                out.insert(out.end(),bytes.begin(),bytes.end());
            }
        } else if constexpr (requires { typename T::allocator_type; }) {
            std::uint32_t count=std::uint32_t(v.size());
            field(count);
            if constexpr (reading) {
                constexpr auto limit=std::is_same_v<typename T::value_type,fire::Ember> ?
                    (512u<<20)/sizeof(fire::Ember) : 1'000'000u;
                if (!ok || count>in.size() || count>limit) { ok=false; return; }
                v.clear();
                for (std::uint32_t i=0;i<count && ok;++i) field(v.emplace_back());
            } else for (auto& item:v) field(item);
        } else if constexpr (requires { v.x; v.y; }) {
            (*this)(v.x,v.y);
            if constexpr (requires { v.z; }) field(v.z);
            if constexpr (requires { v.w; }) field(v.w);
        } else if constexpr (std::is_same_v<T,grid::CellCoord>) (*this)(v.x,v.z);
        else if constexpr (std::is_same_v<T,police::Report>) (*this)(v.centre,v.filed,v.score);
        else if constexpr (std::is_same_v<T,police::History>) (*this)(v.total,v.spawn,v.clock,v.pending,v.active);
        else if constexpr (std::is_same_v<T,police::Checkpoint>) {
            (*this)(v.total,v.spawn,v.clock,v.pending,v.active);
            if constexpr (reading) {
                if (!in.empty()) (*this)(v.costs,v.maintenance,v.smoke,v.closed);
                if (!in.empty()) (*this)(v.began);
            } else if (!v.costs.empty() || !v.maintenance.empty() || !v.smoke.empty() || v.closed>=0. || v.began>=0.) {
                (*this)(v.costs,v.maintenance,v.smoke,v.closed);
                if (v.began>=0.) (*this)(v.began);
            }
        }
        else if constexpr (std::is_same_v<T,police::Claim>)
            (*this)(v.cell,v.seed,v.centre,v.property.size,v.property.premium,v.assessed,v.automatic,v.region);
        else if constexpr (std::is_same_v<T,police::Helicopter>) (*this)(v.pad.site,v.pad.index,v.repair,v.due);
        else if constexpr (std::is_same_v<T,police::Incident>) (*this)(v.call.site,v.call.due,v.last,v.dispatched);
        else if constexpr (std::is_same_v<T,Cell>) {
            (*this)(v.damage,v.glass,v.panels);
            if constexpr (reading) {
                if (!in.empty()) {
                    field(v.damage.charredAt);
                    if (v.damage.charredAt<0.) ok=false;
                    if (!in.empty()) field(v.damage.burntPatches);
                    if (!in.empty()) {
                        field(v.damage.charTimes);
                        if (v.damage.charTimes.size()!=v.damage.trees.size()) ok=false;
                        for (const auto time:v.damage.charTimes)
                            if (time< -1.f || time>float(v.damage.charredAt)) ok=false;
                    }
                }
            } else if (v.damage.charredAt>=0.) {
                field(v.damage.charredAt);
                if (v.damage.burntPatches || !v.damage.charTimes.empty()) field(v.damage.burntPatches);
                if (!v.damage.charTimes.empty()) field(v.damage.charTimes);
            }
        }
        else if constexpr (std::is_same_v<T,Windows>) (*this)(v.seed,v.panes);
        else if constexpr (std::is_same_v<T,gen::BrokenPane>) (*this)(v.floor,v.face,v.opening.min,v.opening.max);
        else if constexpr (std::is_same_v<T,Panel>) (*this)(v.index,v.rest,v.linear,v.angular,v.at,v.rotation,v.active);
        else if constexpr (std::is_same_v<T,BurningPanel>) (*this)(v.cell,v.index,v.local,v.at,v.age,v.duration);
        else if constexpr (std::is_same_v<T,fire::Cell>)
            (*this)(v.coord,v.buildings,v.showroomGlass,v.trees,v.uprooted,v.marks,v.burntFences,v.excavations);
        else if constexpr (std::is_base_of_v<fire::BurnArea,T>) {
            (*this)(v.stage,v.hit,v.bottom,v.top,v.radius);
            if constexpr (std::is_same_v<T,fire::Structure>) {
                auto& d=v.damage;
                auto flags=std::uint8_t(unsigned(v.house) | (d.capacityJ==1 ? 2u : d.capacityJ>0 ? 4u : 0u));
                (*this)(v.seed,v.floors,flags,v.broken,v.extra,v.steel,v.industrial,v.breaches);
                if (flags&2u) {
                    field(d.impactJ);
                    if constexpr (reading) d.capacityJ=1.f;
                }
                if (flags&4u) (*this)(d.capacityJ,d.impactJ,d.heatJ);
                if constexpr (reading) {
                    v.house=bool(flags&1u);
                    if (flags>5 || ((flags&4u) && d.capacityJ<=1.f) || d.impactJ<0.f ||
                        d.impactJ>d.capacityJ || d.heatJ<0.f || d.heatJ>d.roofJ()) ok=false;
                }
            }
        } else if constexpr (std::is_same_v<T,fire::Breach>) {
            // Preserve the original wall, heavy-hit and glazing encodings.
            float size=v.roof ? (v.heavy ? -4.f : -3.f) : v.glassOnly ? -2.f : v.heavy ? -1.f : v.radius;
            (*this)(v.hit,v.bottom,v.top,size);
            if constexpr (reading) {
                if (size<0 && size!=-1.f && size!=-2.f && size!=-3.f && size!=-4.f) ok=false;
                v.glassOnly=size==-2.f;
                v.roof=size==-3.f || size==-4.f;
                v.heavy=size==-1.f || size==-4.f;
                if (size<0.f) field(v.radius);
                else v.radius=size;
                if (v.radius<0) ok=false;
            } else if (size<0.f) field(v.radius);
        } else if constexpr (std::is_same_v<T,fire::Trunk>) (*this)(v.base,v.radius,v.height,v.crown,v.top);
        else if constexpr (std::is_same_v<T,fire::Scorch>) (*this)(v.centre,v.slope,v.radius,v.ownsDecal,v.dropped);
        else if constexpr (std::is_same_v<T,battle::Dugout>)
            (*this)(v.key,v.centre,v.front,v.seats,v.shelter,v.wall,v.bags,v.plate);
        else if constexpr (std::is_same_v<T,Stand>) (*this)(v.cell,v.roots);
        else if constexpr (std::is_same_v<T,Region>) {
            (*this)(v.fireTime,v.fires,v.embers,v.burning,v.battles);
            if constexpr (reading) {
                if (!in.empty()) field(v.stands);
                if (!in.empty()) (*this)(v.fireSavedAt,v.summer);
                if (v.fireSavedAt<0. || v.fireTime<0.) ok=false;
            } else {
                if (!v.stands.empty() || v.fireSavedAt>0.) field(v.stands);
                if (v.fireSavedAt>0.) (*this)(v.fireSavedAt,v.summer);
            }
        }
        else if constexpr (std::is_same_v<T,fire::Building>) {
            // The archive limits fire slots to one million. Use the high
            // byte for the active building's plan. Existing rectangular
            // records have zero there and keep their original byte layout.
            const auto code=(std::uint32_t(v.outline.shape)<<5)|v.outline.tilt;
            auto slot=std::uint32_t(v.slot)|(code<<24);
            (*this)(v.cell,v.origin,v.front,v.view,v.vents,v.levels,slot,v.start,v.extent,v.nextFloor,
                    v.catches,v.falls,v.collapse,v.bottleDelay,v.bottle);
            if constexpr (reading) {
                v.slot=slot&0xffffffu;
                v.outline={town::Profile(slot>>29),std::uint8_t((slot>>24)&31u)};
            }
        } else if constexpr (std::is_same_v<T,fire::Pane>) (*this)(v.centre,v.normal,v.distance);
        else if constexpr (std::is_same_v<T,fire::Building::Level>) (*this)(v.bounds.min,v.bounds.max,v.base,v.top);
        else if constexpr (std::is_same_v<T,fire::Ember>) {
            // Old saves only used the three milestone bits. They resume as independent fires.
            auto state=v.next|(v.inheritedSeconds<<3)|(v.winter ? 0x80000000u : 0u);
            (*this)(v.tree.cell,v.tree.trunk,v.start,state);
            if constexpr (reading) {
                v.next=state&7u;
                v.winter=(state>>31)!=0;
                v.inheritedSeconds=(state&0x7fffffffu)>>3;
                if (v.inheritedSeconds>=fire::kWildfireLife) ok=false;
            }
        }
        else if constexpr (std::is_same_v<T,battle::CampaignState>) (*this)(v.nextSeed,v.fronts);
        else if constexpr (std::is_same_v<T,battle::FrontState>)
            (*this)(v.site,v.turn,v.fraction,v.clock,v.delay,v.remaining,v.retired,v.losses,v.dugouts,v.surveyed);
        else if constexpr (std::is_same_v<T,battle::Loss>) (*this)(v.turn,v.key);
        else if constexpr (std::is_same_v<T,battle::Site>) {
            auto& o=v.opening;
            (*this)(o.seed,o.warmup,o.contact,o.origin,v.centre,v.approach,v.relief,v.buildings);
            for (int i=0;i<2;++i) (*this)(v.fields[i],v.aprons[i],v.staff[i]);
        } else static_assert(sizeof(T)==0,"Missing world save field");
    }
};

template<class T> Bytes pack(const T& value) {
    Archive<false> a{};
    a(value);
    return std::move(a.out);
}

template<class T> bool unpack(std::span<const std::uint8_t> data,T& value) {
    Archive<true> a{{},data};
    T loaded{};
    a(loaded);
    if (!a.ok || !a.in.empty()) return false;
    value=std::move(loaded);
    return true;
}
}

static bool valid(const police::History& loaded) {
    if (loaded.clock<0. || loaded.spawn>loaded.total) return false;
    const auto ordered=[](const auto& events,double after,double until) {
        for (const auto& e:events) {
            if (!e.score || e.filed<after || e.filed>until || e.filed<0.) return false;
            after=e.filed;
        }
        return true;
    };
    return ordered(loaded.active,loaded.clock-police::kExpiry,loaded.clock) &&
           ordered(loaded.pending,loaded.clock,loaded.clock+police::kReportingDelay);
}

Bytes encode(const police::History& v) { return pack(v); }
bool decode(std::span<const std::uint8_t> data,police::History& v) {
    police::History loaded;
    if (!unpack(data,loaded) || !valid(loaded)) return false;
    v=std::move(loaded);
    return true;
}

Bytes encode(const police::Checkpoint& v) { return pack(v); }
bool decode(std::span<const std::uint8_t> data,police::Checkpoint& v) {
    police::Checkpoint loaded;
    if (!unpack(data,loaded) || !valid(loaded) || loaded.smoke.size()>96 ||
        loaded.closed>loaded.clock || loaded.closed< -1. || loaded.began>loaded.clock || loaded.began< -1.) return false;
    for (const auto& c:loaded.costs) {
        const auto size=c.property.size;
        if (size.x<=0 || size.y<=0 || size.x>10000 || size.y>10000 ||
            c.property.premium<=0. || c.property.premium>10.) return false;
    }
    for (const auto& h:loaded.maintenance)
        if (!h.pad.site || h.pad.index<0 || h.pad.index>1 || h.due<0. ||
            h.due>loaded.clock+police::kExpiry) return false;
    for (const auto& fire:loaded.smoke)
        if (fire.last<0. || fire.last>loaded.clock || fire.call.due<0. ||
            fire.call.due>loaded.clock+240.) return false;
    v=std::move(loaded);
    return true;
}

Bytes encode(const Cell& v) { return pack(v); }
Bytes encode(const Region& v) { return pack(v); }
bool decode(std::span<const std::uint8_t> data,Cell& v) { return unpack(data,v); }
bool decode(std::span<const std::uint8_t> data,Region& v) { return unpack(data,v); }

}

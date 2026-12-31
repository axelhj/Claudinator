#pragma once

#include "fire.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <vector>

namespace fire {

// A multi-source grass and crown front on a 32 m grid. A step takes at
// least a minute, so every path into a bucket is known before it runs.
// First arrival owns a patch. A later overlapping fire cannot re-light
// it or extend the five-hour deadline of an earlier ignition.
class Front {
    static constexpr int interval=60;
public:
    using Coord=grid::CellCoord;
    struct Arrival {
        std::uint16_t at=std::numeric_limits<std::uint16_t>::max(),expiry=0;
    };
    struct Block {
        Coord cell{};
        std::array<std::uint8_t,64> fuel{};
        std::array<Arrival,64> reached{};
        bool ready=false;
        std::uint64_t burnt=0;
    };
    struct Place {
        Coord cell;
        unsigned patch;
        Place offset(int x,int z) const {
            x+=int(patch%8)+8;
            z+=int(patch/8)+8;
            return {{cell.x+x/8-1,cell.z+z/8-1},unsigned(x%8+(z%8)*8)};
        }
    };
    explicit Front(int through) : through_(std::clamp(through,0,int(kWildfireLife))),
                                  buckets_(through_/interval+1) {}

    void ignite(Place p,int expiry) {
        auto& current=block(p.cell);
        auto& v=current.reached[p.patch];
        if (!v.expiry) buckets_[0].push_back(p);
        v.at=0;
        v.expiry=std::uint16_t(std::clamp(std::max(expiry,int(v.expiry)),0,int(kWildfireLife)));
    }

    template<class Prepare>
    bool spread(Prepare prepare) {
        std::vector<Block*> fresh;
        for (std::size_t tick=0;tick<buckets_.size();++tick) {
            const auto& pending=buckets_[tick];
            if (pending.empty()) continue;
            fresh.clear();
            for (auto p:pending) {
                for (int z:{-1,1}) for (int x:{-1,1}) {
                    auto& b=block(p.offset(x,z).cell);
                    if (b.ready) continue;
                    b.ready=true;
                    fresh.push_back(&b);
                }
            }
            if (!fresh.empty()) prepare(fresh);
            for (auto p:pending) {
                auto& b=block(p.cell);
                const auto a=b.reached[p.patch];
                if (a.at/interval!=int(tick) || !b.fuel[p.patch] || a.expiry<a.at+kSnagAge) continue;
                b.burnt|=std::uint64_t(1)<<p.patch;
                for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
                    if (!x && !z) continue;
                    const auto q=p.offset(x,z);
                    auto& next=block(q.cell);
                    if (!next.fuel[q.patch]) continue;
                    if (x && z && (!open(p.offset(x,0)) || !open(p.offset(0,z)))) continue;
                    const int resistance=(510-b.fuel[p.patch]-next.fuel[q.patch])/8;
                    const int cost=(102+resistance)*(x && z ? 141 : 100)/100;
                    const int time=a.at+cost;
                    if (time>through_ || time+kSnagAge>a.expiry) continue;
                    auto& dest=next.reached[q.patch];
                    if (time>dest.at || (time==dest.at && dest.expiry>=a.expiry)) continue;
                    if (time/interval!=dest.at/interval) buckets_[time/interval].push_back(q);
                    dest={std::uint16_t(time),a.expiry};
                }
            }
            if (blocks_.size()>maxBlocks) return false;
        }
        return true;
    }

    const auto& blocks() const { return blocks_; }
private:
    static constexpr std::size_t maxBlocks=32768;
    int through_;
    std::vector<std::vector<Place>> buckets_;
    std::unordered_map<std::uint64_t,Block> blocks_;
    Block& block(Coord c) {
        auto& b=blocks_[grid::key(c)];
        b.cell=c;
        return b;
    }
    bool open(Place p) { return block(p.cell).fuel[p.patch]>0; }
};

}

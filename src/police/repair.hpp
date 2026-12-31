#pragma once

#include "gen/aircraft.hpp"
#include "police/checkpoint.hpp"

#include <unordered_map>

namespace police {

inline Dollars aircraftPrice(gen::Craft model) {
    using C=gen::Craft;
    switch (model) {
        case C::Ultralight: return 90'000;
        case C::Cessna: return 450'000;
        case C::Bomber: return 1'250'000;
        case C::Heli: case C::PoliceHeli: return 4'500'000;
        case C::Jet: return 12'000'000;
        case C::AttackHeli: return 32'000'000;
        case C::Fighter: return 75'000'000;
        case C::Widebody: return 220'000'000;
        default: return 0;
    }
}

class Repairs {
    std::unordered_map<std::uint32_t,Dollars> paid_;
public:
    // The Jolt sequence number distinguishes successive vehicles that
    // reuse the same slot. Never charge more than one replacement.
    Dollars add(std::uint32_t id,Dollars estimate,Dollars price) {
        if (!estimate || !price) return 0;
        auto& current=paid_[id];
        const auto cost=std::min(estimate,price-std::min(price,current));
        current+=cost;
        return cost;
    }
    template<class Alive>
    void prune(Alive alive) {
        if (paid_.size()>=128) std::erase_if(paid_,[&](const auto& pair){ return !alive(pair.first); });
    }
};


class Hangar {
    std::vector<Helicopter> craft_;
    Helicopter& find(Pad pad) {
        for (auto& h:craft_) if (h.pad==pad) return h;
        return craft_.emplace_back(Helicopter{pad});
    }
public:
    void restore(std::vector<Helicopter> saved) { craft_=std::move(saved); }
    std::vector<Helicopter> maintenance(double now) const {
        std::vector<Helicopter> saved;
        for (auto h:craft_) if (h.pad.site && (h.repair || h.due>now)) {
            h.away=false;
            saved.push_back(h);
        }
        return saved;
    }
    bool available(Pad pad,double now) const {
        for (const auto& h:craft_) if (h.pad==pad) return !h.away && now>=h.due;
        return true;
    }
    bool replacing(Pad pad,double now) const {
        for (const auto& h:craft_) if (h.pad==pad) return now<h.due;
        return false;
    }
    void deploy(Pad pad,bool deployed) { if (pad.site) find(pad).away=deployed; }
    Dollars damage(Pad pad,Dollars loss,double now) {
        auto& h=find(pad);
        if (now<h.due) return 0;
        const auto price=aircraftPrice(gen::Craft::PoliceHeli);
        const auto bill=std::min(price-h.repair,loss);
        h.repair+=bill;
        if (h.repair>=price) {
            h.repair=0;
            h.due=now+kExpiry;
            h.away=false;
        }
        return bill;
    }
};

}

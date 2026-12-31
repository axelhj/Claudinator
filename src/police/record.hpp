#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace police {

using Dollars=std::uint64_t;
inline constexpr Dollars kSmallLimit=10'000'000,kScramLimit=100'000'000,kMaxPerimeterLoss=7'000'000'000;
inline constexpr double kReportingDelay=180.,kExpiry=1200.,kSpot=100.,kLose=1000.,kChaseLimit=600.;

inline double perimeter(double amount) {
    return 100.+(10'000'000.-100.)*std::clamp(amount/double(kMaxPerimeterLoss),0.,1.);
}

inline int severity(double amount) {
    return amount<=0. ? 0 : amount<=kSmallLimit ? 1 : amount<kScramLimit ? 2 : 3;
}

struct Report {
    glm::dvec2 centre{};
    double filed{};
    Dollars score{};
    std::uint64_t witness{};
};

struct History {
    Dollars total{},spawn{};
    double clock{};
    std::vector<Report> pending,active;
};

struct Wanted {
    int level{};
    double radius{};
    glm::dvec2 centre{};
    bool contains(glm::dvec2 p) const { return level && glm::distance(p,centre)<=radius; }
};

class Record {
    History history_;
    Wanted wanted_;
    static void credit(Dollars& total,Dollars value) {
        total+=std::min(value,std::numeric_limits<Dollars>::max()-total);
    }
    void refresh() {
        double score=0.,loss=0.,remaining=0.;
        for (const auto& event:history_.active) {
            const double fraction=1.-(history_.clock-event.filed)/kExpiry;
            score+=event.score*std::min(1.,2.*fraction);
            loss+=event.score*fraction;
            remaining=std::max(remaining,fraction);
        }
        wanted_.level=severity(score);
        wanted_.radius=std::max(0.,perimeter(loss)-100.*(1.-remaining));
    }
    void file(Report event) {
        auto& entries=history_.active;
        // A burst of impacts produces one report per second. Old offences
        // still expire on schedule if the player keeps shooting.
        if (entries.empty() || event.filed-entries.back().filed>=1.) entries.push_back(event);
        else {
            credit(entries.back().score,event.score);
            entries.back().centre=event.centre;
        }
        wanted_.centre=event.centre;
    }
public:
    const auto& history() const { return history_; }
    const auto& wanted() const { return wanted_; }
    void restore(History state) {
        history_=std::move(state);
        // IDs belong to one local pedestrian pool. A witness who has
        // streamed out can still call, but a newly spawned walker can't cancel it.
        for (auto& event:history_.pending) event.witness=0;
        if (!history_.active.empty()) wanted_.centre=history_.active.back().centre;
        refresh();
    }
    void lifetimeLoss(Dollars damage) { credit(history_.total,damage); }
    void offence(glm::dvec2 centre,Dollars damage,Dollars score,std::uint64_t witness,bool automatic) {
        lifetimeLoss(damage);
        credit(history_.spawn,damage);
        if (!score) return;
        const double now=history_.clock;
        if (automatic) {
            file({centre,now,score,0});
            refresh();
            return;
        }
        auto& pending=history_.pending;
        const double due=now+kReportingDelay;
        for (auto i=pending.rbegin();i!=pending.rend() && due-i->filed<1.;++i) {
            if (i->witness!=witness || glm::distance(i->centre,centre)>kSpot) continue;
            credit(i->score,score);
            return;
        }
        pending.push_back({centre,due,score,witness});
    }
    void incapacitated(std::uint64_t witness) {
        if (witness) std::erase_if(history_.pending,[&](const auto& e){return e.witness==witness;});
    }
    void advance(double dt) {
        if (dt<=0.) return;
        history_.clock+=dt;
        const auto due=[&](const auto& e){return e.filed<=history_.clock;};
        auto& pending=history_.pending;
        if (!pending.empty() && due(pending.front())) {
            auto end=pending.begin();
            while (end!=pending.end() && due(*end)) file(*end++);
            pending.erase(pending.begin(),end);
        }
        if (history_.active.empty()) return;
        if (history_.clock-history_.active.front().filed>=kExpiry)
            std::erase_if(history_.active,[&](const auto& e){return history_.clock-e.filed>=kExpiry;});
        refresh();
    }
    void subdued() {
        wanted_={};
        history_.active.clear();
        history_.pending.clear();
        history_.spawn=0;
    }
};

}

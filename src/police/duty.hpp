#pragma once

#include "police/dispatch.hpp"
#include "police/claims.hpp"
#include "police/repair.hpp"
#include "regions.hpp"

namespace police {

struct Duty {
    Record record;
    Claims claims;
    Repairs repairs;
    Hangar hangar;
    Dispatch dispatch;
    SmokeWatch smoke;
    std::vector<glm::dvec2> blips;

    Checkpoint snapshot() const {
        Checkpoint save;
        static_cast<History&>(save)=record.history();
        save.costs=claims.pending();
        save.maintenance=hangar.maintenance(save.clock);
        save.smoke=smoke.pending();
        save.closed=dispatch.closed();
        save.began=dispatch.began();
        return save;
    }

    void restore(Checkpoint save,const town::RegionFrame& frame) {
        // Use the nearest image on the wrapping planet. A search can
        // cross the outer chart seam, including a diagonal crossing.
        if (frame.planetary) {
            constexpr double period=town::kChartSpan*town::kChartSide;
            const auto wrap=[&](glm::dvec2& p) {
                p-=period*glm::round((p-frame.origin)/period);
            };
            for (auto& r:save.active) wrap(r.centre);
            for (auto& r:save.pending) wrap(r.centre);
            for (auto& s:save.smoke) wrap(s.call.site);
        }
        claims.restore(std::move(save.costs));
        hangar.restore(std::move(save.maintenance));
        smoke.restore(std::move(save.smoke));
        dispatch.restore(save.closed,save.began);
        record.restore(std::move(save));
    }

    void standDown() {
        dispatch={};
        claims.clear();
        blips.clear();
        record.subdued();
    }
};

}

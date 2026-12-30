#pragma once

#include "province_survey.hpp"

struct TicketDestination {
    unsigned region;
    int station;
    bool airport=false;
    // The first page always names the same physical gateways. The rest
    // of the board indexes nearby terminals in the live plan.
    bool gateway=false;

    bool local(const town::RegionFrame& from) const {
        return region==from.id && (!gateway || !from.streaming ||
            from.province==town::province::startingWindow(from).province);
    }
};

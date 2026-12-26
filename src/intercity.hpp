#pragma once

namespace town {
class Plan;
struct RoadNet;
void connectRemoteCities(const Plan& plan, RoadNet& net);
}

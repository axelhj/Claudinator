#pragma once

namespace town {
class Plan;
struct RoadNet;
inline constexpr double kIntercityArterialWidth = 12.0;
void connectRemoteCities(const Plan& plan, RoadNet& net);
}

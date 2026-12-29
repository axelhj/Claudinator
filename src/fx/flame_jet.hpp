#pragma once

namespace fx {

// Diameter in metres at distance d along the rendered stream.
constexpr float flameDiameter(float d) { return .39f+.19f*d; }

}

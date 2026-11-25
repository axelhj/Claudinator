// Shared shader code. Included with #include "common.glsl" (never has #version).

const vec3 kSunDir = normalize(vec3(0.45, 0.8, 0.3));  // direction toward the sun
const vec3 kSunColor = vec3(1.0, 0.95, 0.85);

// Linear colour to display (sRGB-ish). Replaced by real tonemapping in step 1a.
vec3 linearToDisplay(vec3 c) { return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)); }

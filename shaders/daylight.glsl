// The time of day (src/daylight.hpp), one block bound once a frame (Renderer::draw):
// x the light (1 by day, less at night), y the night (0..1), z the glow of lamps and windows.
layout(std140, binding = 7) uniform Daylight {
    vec4 uDaylight;
};

// Light that comes from the sun or sky, at the time of day: dimmed and turned a moonlit blue
// at night. Linear in c (so it works on fogged and premultiplied colour); add glows after.
vec3 nightLight(vec3 c) {
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return mix(c, lum * vec3(0.5, 0.65, 1.0), 0.75 * uDaylight.y) * uDaylight.x;
}

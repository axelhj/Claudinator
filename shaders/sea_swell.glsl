// Each term is (kx, kz, angular frequency, amplitude), uploaded from src/sea.hpp.
uniform vec4 uSwell[3];
uniform float uTime;

float swellPhase(vec4 w, vec2 world, int i) {
    return dot(w.xy, world) - w.z * uTime + 0.73 * i;
}

float swellHeight(vec2 world) {
    float h = 0.0;
    for (int i = 0; i < 3; ++i) {
        vec4 w = uSwell[i];
        h += w.w * sin(swellPhase(w, world, i));
    }
    return h;
}

float swellFade(vec2 toEye) {
    return 1.0 - smoothstep(770.0, 1540.0, length(toEye));
}

vec2 swellSlope(vec2 world, vec2 toEye) {
    float fade = swellFade(toEye);
    if (fade <= 0.0) return vec2(0.0);
    vec2 s = vec2(0.0);
    for (int i = 0; i < 3; ++i) {
        vec4 w = uSwell[i];
        s += w.w * cos(swellPhase(w, world, i)) * w.xy;
    }
    return s * fade;
}

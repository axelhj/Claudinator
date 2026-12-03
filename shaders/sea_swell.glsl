// Each term is (kx, kz, angular frequency, amplitude), uploaded from src/sea.hpp.
uniform vec4 uSwell[4];
uniform float uSwellPhase[4];
uniform float uTime;

float swellPhase(vec4 w, vec2 local, int i) {
    return dot(w.xy, local) + uSwellPhase[i];
}

float swellHeight(vec2 local) {
    float h = 0.0;
    for (int i = 0; i < 4; ++i) {
        vec4 w = uSwell[i];
        h += w.w * sin(swellPhase(w, local, i));
    }
    return h;
}

float swellFade(vec2 toEye) {
    return 1.0 - smoothstep(770.0, 1540.0, length(toEye));
}

vec2 swellSlope(vec2 local, vec2 toEye) {
    float fade = swellFade(toEye);
    if (fade <= 0.0) return vec2(0.0);
    vec2 s = vec2(0.0);
    for (int i = 0; i < 4; ++i) {
        vec4 w = uSwell[i];
        s += w.w * cos(swellPhase(w, local, i)) * w.xy;
    }
    return s * fade;
}

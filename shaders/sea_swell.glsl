                                                                                  

float swellPhase(vec4 w, vec2 local, int i) {
    return dot(w.xy, local) + uSwellPhase[i];
}

// Keep the short riding wave close to the observer, where its wavelength
// spans enough mesh samples. Fade the same component out of the normal.
float resolvedSwell(vec4 wave, float distanceToEye) {
    return 1.0 - smoothstep(13.0, 23.0, distanceToEye * length(wave.xy));
}

float swellHeight(vec2 local, float distanceToEye) {
    float h = 0.0;
    for (int i = 0; i < 4; ++i) {
        vec4 w = uSwell[i];
        h += resolvedSwell(w, distanceToEye) * w.w * sin(swellPhase(w, local, i));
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
        s += resolvedSwell(w, length(toEye)) * w.w * cos(swellPhase(w, local, i)) * w.xy;
    }
    return s * fade;
}

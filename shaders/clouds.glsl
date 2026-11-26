// Fair-weather cumulus in a thin layer (stage 10). Needs common.glsl first; the coverage map is
// baked by bake_clouds.frag and drifts with the wind. Included with #include "clouds.glsl".
// Coverage sets each column's top (domes over a flat base); the camera stays below the layer.

const float kCloudBase = 1200.0;   // metres
const float kCloudTop = 1600.0;    // the tallest domes reach this
const float kCloudTile = 12000.0;  // metres per repeat of the coverage map
const vec2 kCloudWind = vec2(7.0, 2.5);  // m/s
const float kCloudExtinction = 0.012;    // per metre at full density
const int kCloudSteps = 24;

layout(binding = 8) uniform sampler2D uCloudMap;

// Coverage in [0, 1] above world xz at `seconds` on the cloud clock.
float cloudCoverage(vec2 worldXZ, float seconds) {
    return texture(uCloudMap, (worldXZ - kCloudWind * seconds) / kCloudTile).r;
}

// Density in [0, 1] at a world point: solid below the column's top, soft at base and top.
float cloudDensity(vec3 p, float seconds) {
    float h = (p.y - kCloudBase) / (kCloudTop - kCloudBase);
    if (h < 0.0 || h > 1.0) return 0.0;
    // sqrt rounds each column's top into a dome (coverage rises linearly from a cloud's edge).
    float top = sqrt(cloudCoverage(p.xz, seconds));
    return smoothstep(0.0, 0.3, top - h) * smoothstep(0.0, 0.08, h);
}

float henyeyGreenstein(float cosTheta, float g) {
    float d = 1.0 + g * g - 2.0 * g * cosTheta;
    return (1.0 - g * g) / (4.0 * PI * d * sqrt(d));
}

// Fraction of sunlight that passes the layer above a world point (one fetch where the sun ray
// crosses the middle of the layer): cloud shadows on the ground and the sea.
float cloudShadow(vec3 p, float seconds) {
    float t = max(0.5 * (kCloudBase + kCloudTop) - p.y, 0.0) / kSunDir.y;
    float coverage = cloudCoverage(p.xz + kSunDir.xz * t, seconds);
    return mix(1.0, 0.4, smoothstep(0.05, 0.35, coverage));
}

// Clouds seen from `origin` (world, below the layer) along `dir` (up): rgb = in-scattered light,
// a = transmittance of what lies behind. `jitter` in [0, 1) offsets the steps (no banding).
vec4 marchClouds(vec3 origin, vec3 dir, float seconds, float jitter) {
    if (dir.y <= 0.01) return vec4(0.0, 0.0, 0.0, 1.0);
    float t0 = (kCloudBase - origin.y) / dir.y, t1 = (kCloudTop - origin.y) / dir.y;
    float dt = (t1 - t0) / float(kCloudSteps);
    float cosTheta = dot(dir, kSunDir);
    // Forward scatter (silver lining) plus some back scatter; x3 stands in for multiple scattering.
    float phase = 3.0 * mix(henyeyGreenstein(cosTheta, -0.2), henyeyGreenstein(cosTheta, 0.65), 0.6);
    vec3 sun = kSunColor * kSunIlluminance;
    vec3 sky = PI * skyRadiance(vec3(0.0, 1.0, 0.0));
    vec3 light = vec3(0.0);
    float transmittance = 1.0;
    for (int i = 0; i < kCloudSteps && transmittance > 0.02; ++i) {
        vec3 p = origin + dir * (t0 + (float(i) + jitter) * dt);
        float density = cloudDensity(p, seconds);
        if (density <= 0.0) continue;
        float sigma = kCloudExtinction * density;
        // Two taps toward the sun: Beer for the light reaching p, powder darkens thin edges.
        float od = kCloudExtinction * (cloudDensity(p + kSunDir * 40.0, seconds) * 60.0 +
                                       cloudDensity(p + kSunDir * 160.0, seconds) * 180.0);
        float beer = max(exp(-od), 0.3 * exp(-0.25 * od));
        float powder = 1.0 - exp(-2.0 * sigma * 60.0);
        float h = (p.y - kCloudBase) / (kCloudTop - kCloudBase);
        vec3 ambient = sky * mix(0.08, 0.3, h);  // sky-lit tops, darker bases
        vec3 source = sun * beer * mix(1.0, powder, 0.5) * phase + ambient;
        float stepT = exp(-sigma * dt);
        light += transmittance * source * (1.0 - stepT);  // integrated over the step
        transmittance *= stepT;
    }
    return vec4(light, transmittance);
}

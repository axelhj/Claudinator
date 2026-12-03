// Cumulus in a layer at a fixed height in the world (stages 10, 23). Needs common.glsl first;
// the coverage map is baked by bake_clouds.frag and drifts with the wind. Included with
// #include "clouds.glsl". Each column's coverage sets its top (domes over a flat base); the
// march clips its ray to the layer, so the camera can be below, inside or above it.

const float kCloudBase = 1200.0;   // metres
const float kCloudTop = 3100.0;    // the tallest clouds reach this
const float kCloudTile = 24000.0;  // metres per repeat of the coverage map
const vec2 kCloudWind = vec2(7.0, 2.5);  // m/s
const float kCloudExtinction = 0.012;    // per metre at full density
const float kCloudMarch = 5000.0;        // longest stretch of a ray marched inside the layer
const float kCloudStep = 100.0;  // metres between samples, but
const int kCloudSteps = 32;      // at most this many
const float kCloudFine = 30.0;  // m, the short steps inside a cloud

layout(binding = 8) uniform sampler2D uCloudMap;

// Above world xz at `seconds` on the cloud clock: r = coverage, g = darkness, b = height (of the
// layer reached at full coverage), each in [0, 1].
vec3 cloudCoverage(vec2 worldXZ, float seconds) {
    return texture(uCloudMap, (worldXZ - kCloudWind * seconds) / kCloudTile).rgb;
}

// Density in [0, 1] at a world point: solid below the column's top, soft at base and top.
// `dark` gets the column's darkness; `lumpy` adds the detail (one more fetch).
float cloudDensity(vec3 p, float seconds, bool lumpy, float footprint, out float dark) {
    dark = 0.0;
    float h = (p.y - kCloudBase) / (kCloudTop - kCloudBase);
    if (h < 0.0 || h > 1.0) return 0.0;
    // Ray steps vary per pixel, so use a defined footprint inside the march.
    float texels = footprint * float(textureSize(uCloudMap, 0).x);
    float mip = log2(max(1.0, texels / kCloudTile));
    vec3 c = textureLod(uCloudMap, (p.xz - kCloudWind * seconds) / kCloudTile, mip).rgb;
    dark = c.g;
    if (c.r <= 0.0) return 0.0;
    // In the cloud's own height (hr: 1 at its tallest), the power makes each column a dome with
    // steep sides and a broad top (coverage rises linearly from a cloud's edge); the map again,
    // small and sliding with height, bites lumps out of the sides and top (cauliflower).
    float detailMip = log2(max(1.0, texels / 3100.0));
    vec2 detailUv = (p.xz - kCloudWind * seconds) / 3100.0 + vec2(p.y / 1900.0, -p.y / 2700.0);
    float lumps = lumpy ? textureLod(uCloudMap, detailUv, detailMip).a : 0.5;
    float base = 0.065 * (1.0 - c.r) + 0.10 * (lumps - 0.25);
    float hr = (h - base) / max(c.b - base, 0.05);
    float dome = pow(c.r, 0.38) - hr - 0.08;
    float erosion = (lumps - 0.5) * mix(0.30, 0.75, clamp(hr, 0.0, 1.0));
    return smoothstep(0.0, 0.15, dome - erosion) * smoothstep(0.0, 0.045, h - base);
}

float cloudDensity(vec3 p, float seconds, float footprint) {  // smooth (the light taps toward the sun)
    float dark;
    return cloudDensity(p, seconds, false, footprint, dark);
}

float henyeyGreenstein(float cosTheta, float g) {
    float d = 1.0 + g * g - 2.0 * g * cosTheta;
    return (1.0 - g * g) / (4.0 * PI * d * sqrt(d));
}

// Fraction of sunlight that passes the layer above a world point (one fetch where the sun ray
// crosses the lower layer): cloud shadows on the ground and the sea.
float cloudShadow(vec3 p, float seconds) {
    float t = max(kCloudBase + 300.0 - p.y, 0.0) / kSunDir.y;
    vec3 c = cloudCoverage(p.xz + kSunDir.xz * t, seconds);
    return mix(1.0, mix(0.43, 0.26, c.g), smoothstep(0.12, 0.54, c.r));
}

// Clouds seen from `origin` (world) along `dir` up to `maxT` metres (what lies behind): rgb =
// in-scattered light, a = transmittance, both already faded into the haze with distance.
// `jitter` in [0, 1) offsets the steps (no banding).
vec4 marchClouds(vec3 origin, vec3 dir, float seconds, float jitter, float maxT) {
    // The ray's stretch inside the layer.
    float t0 = 0.0, t1 = maxT;
    if (abs(dir.y) > 1e-4) {
        float a = (kCloudBase - origin.y) / dir.y, b = (kCloudTop - origin.y) / dir.y;
        t0 = max(min(a, b), 0.0);
        t1 = min(max(a, b), maxT);
    } else if (origin.y < kCloudBase || origin.y > kCloudTop) {
        return vec4(0.0, 0.0, 0.0, 1.0);
    }
    t1 = min(t1, t0 + kCloudMarch);
    if (t1 <= t0) return vec4(0.0, 0.0, 0.0, 1.0);
    // Far clouds fade into the horizon haze.
    float haze = exp(-t0 / 14000.0);
    if (haze < 0.01) return vec4(0.0, 0.0, 0.0, 1.0);

    // Big steps through distant clear air. Near the camera, use a short, stable
    // sampling interval so neighbours see the same cloud even when flying inside it.
    int steps = clamp(int((t1 - t0) / kCloudStep), 8, kCloudSteps);
    float big = (t1 - t0) / float(steps);
    float cosTheta = dot(dir, kSunDir);
    // Forward scatter (silver lining) plus some back scatter; x3 stands in for multiple scattering.
    float phase = 3.0 * mix(henyeyGreenstein(cosTheta, -0.2), henyeyGreenstein(cosTheta, 0.65), 0.6);
    vec3 sun = kSunColor * kSunIlluminance;
    vec3 sky = PI * skyRadiance(vec3(0.0, 1.0, 0.0));
    vec3 light = vec3(0.0);
    float transmittance = 1.0;
    float t = t0;
    bool fine = false;
    int empty = 0;
    const int budget = kCloudSteps + 24;
    float offset = mix(0.22, 0.78, jitter);
    for (int i = 0; i < budget && t < t1 && transmittance > 0.05; ++i) {
        float remaining = t1 - t;
        float fineStep = min(big, mix(kCloudFine, 57.0, smoothstep(500.0, 5000.0, t)));
        float samplesLeft = float(budget - i);
        float budgetStep = remaining / samplesLeft * (1.0 - smoothstep(4.0, 18.0, samplesLeft));
        float dt = min(remaining, max(budgetStep, fine ? fineStep : big));
        vec3 p = origin + dir * (t + offset * dt);
        float dark;
        float footprint = max(2.0, 0.004 * t);
        float density = cloudDensity(p, seconds, true, footprint, dark);
        if (!fine && density > 0.0) {
            fine = true, empty = 0;
            // Refine from the start of this unintegrated interval. Rewinding
            // a previously sampled interval gives the front extra extinction
            // and light, with discontinuities where neighbouring rays switch.
            float refined = min(remaining, max(budgetStep, fineStep));
            if (refined < dt) {
                dt = refined;
                p = origin + dir * (t + offset * dt);
                density = cloudDensity(p, seconds, true, footprint, dark);
            }
        }
        t += dt;
        if (density <= 0.0) {
            if (fine && ++empty > 4) fine = false;
            continue;
        }
        empty = 0;
        // Dark clouds are denser and let less light in (rain clouds); light ones are puffs.
        float extinction = kCloudExtinction * (0.6 + 2.0 * dark);
        float sigma = extinction * density;
        // The near light tap sees the same cloud surface as the view ray. The
        // broad tap filters out the small lobes that the sun lights through.
        float lightDark;
        float nearDensity = cloudDensity(p + kSunDir * 55.0, seconds, true, max(footprint, 14.0), lightDark);
        float farDensity = cloudDensity(p + kSunDir * 170.0, seconds, max(footprint, 45.0));
        float od = extinction * (density * 32.0 + nearDensity * 90.0 + farDensity * 138.0);
        float beer = mix(exp(-od), exp(-0.25 * od), 0.33);
        float powder = 1.0 - exp(-2.0 * sigma * 60.0);
        float h = (p.y - kCloudBase) / (kCloudTop - kCloudBase);
        vec3 ambient = sky * mix(0.08, 0.3, sqrt(h)) * (1.0 - 0.7 * dark);  // sky-lit tops, darker bases
        vec3 source = sun * beer * mix(1.0, powder, 0.5) * phase * (1.0 - 0.6 * dark) + ambient;
        float stepT = exp(-sigma * dt);
        light += transmittance * source * (1.0 - stepT);  // integrated over the step
        transmittance *= stepT;
    }
    return vec4(light * haze, 1.0 - haze * (1.0 - transmittance));
}

                                                                                              
                                                                                        
                                                                                            
                                                                                    

#include "cloud_layer.glsl"
const float kCloudTile = 24000.0;                                          
const vec2 kCloudWind = vec2(7.0, 2.5);        
const float kCloudExtinction = 0.012;                                
const float kCloudMarch = 5000.0;                                                            
const float kCloudFarMarch = 17000.0;
const float kCloudStep = 100.0;                                
const int kCloudSteps = 32;                          
const float kCloudFine = 30.0;                                      

layout(binding = 8) uniform sampler2D uCloudMap;

                                                                                                 
                                                   
// Open gaps in the sheet while retaining opaque cumulus cores.
float brokenCloud(float coverage) {
    return max(0., coverage - .24 * uCloudBreaks * (1. - coverage));
}

                                                                                          
                                                                               
float cloudDensity(vec3 p, float seconds, bool lumpy, float footprint, out float dark) {
    dark = 0.0;
    float h = (p.y - kCloudBase) / (kCloudTop - kCloudBase);
    if (h < 0.0 || h > 1.0) return 0.0;
                                                                             
    float texels = footprint * float(textureSize(uCloudMap, 0).x);
    float mip = log2(max(1.0, texels / kCloudTile));
    vec3 c = textureLod(uCloudMap, (p.xz - kCloudWind * seconds) / kCloudTile, mip).rgb;
    // Thicken the existing bank before rainfall. A thin rolling lower
    // deck fills its gaps during a storm without a second march.
    float cover = smoothstep(.24, .93, uWeather.z);
    c.r = brokenCloud(c.r);
    c.r = mix(c.r, max(c.r, .26 * (1. - c.g)), cover);
    c.b = max(c.b, .47 * cover);
    dark = mix(c.g, .35 + .6 * c.g, cover);
    if (c.r <= 0.0) return 0.0;
                                                                                                
                                                                                                
                                                                                         
    // Two oblique cuts through the same drifting field. A single cut
    // extruded the same ridge from the cloud base to its sunlit crown.
    float broad = 0., fine = 0.;
    if (lumpy) {
        vec2 q = p.xz - kCloudWind * seconds;
        vec2 buoyancy = vec2(.37, -.22) * (p.y - kCloudBase);
        float mipBroad = log2(max(1., texels / 3690.));
        float mipFine = log2(max(1., texels / 1420.));
        broad = textureLod(uCloudMap, (q + buoyancy) / 3690., mipBroad).a - .5;
        vec2 curl = vec2(-.61, -.9) * (p.y - kCloudBase) + broad * vec2(191., -94.);
        vec2 cell = mat2(.8, .6, -.6, .8) * (q + curl);
        fine = textureLod(uCloudMap, cell / 1420., mipFine).a - .5;
    }
    float base = .026 + .062 * (1. - c.r) + .118 * broad + .072 * fine;
    float hr = (h - base) / max(c.b - base, .05);
    float dome = pow(c.r, .46) - hr - .07;
    float rim = smoothstep(.08, .68, hr);
    float erosion = mix(.36, .86, rim) * broad + mix(.22, .45, rim) * fine;
    float layerEdge = smoothstep(0., .035, h) * (1. - smoothstep(.965, 1., h));
    float edge = smoothstep(-.02, .19, dome - erosion);
    return layerEdge * edge * smoothstep(0., .056, h - base);
}

float cloudDensity(vec3 p, float seconds, float footprint) {                                           
    float dark;
    return cloudDensity(p, seconds, false, footprint, dark);
}

float henyeyGreenstein(float cosTheta, float g) {
    float d = 1.0 + g * g - 2.0 * g * cosTheta;
    return (1.0 - g * g) / (4.0 * PI * d * sqrt(d));
}

                                                                                              
                                                                     
float cloudShadow(vec3 p, float seconds) {
    if (uSunshine >= 1.0) return 1.0;
    float t = max(kCloudBase + 300.0 - p.y, 0.0) / kSunDir.y;
    vec2 sampleAt = p.xz + kSunDir.xz * t - kCloudWind * seconds;

    vec3 c = textureLod(uCloudMap, sampleAt / kCloudTile, 0.0).rgb;
    return mix(1.0, mix(0.43, 0.26, c.g), (1.0 - uSunshine) * (1.0 - 0.84 * uDaylight.w) *
               (1.0 - 0.54 * uWeather.z) * smoothstep(0.12, 0.54, brokenCloud(c.r)));
}

                                                                                              
                                                                                         
                                                     
float surfaceCloudShadow(vec3 position) {
    if ((uDebugOff & 16u) != 0u) return 1.0;
    return cloudShadow(position + vec3(uRenderOrigin.x, 0.0, uRenderOrigin.y), uCloudTime);
}


float roadCloudShadow(float cloud, vec2 horizontalDistance) {
    float reach = 1.0 - smoothstep(1000.0, 2100.0, length(horizontalDistance));
    return mix(1.0, cloud, 0.82 * reach);
}

vec4 marchClouds(vec3 origin, vec3 dir, float seconds, float jitter, float maxT) {
                                          
    vec2 layer = cloudLayerInterval(origin.y, dir.y);
    float t0 = layer.x, t1 = min(layer.y, maxT);
    float farStart = t0 + kCloudMarch - 700.0;
    float farEnd = min(t1, t0 + kCloudFarMarch);
    t1 = min(t1, t0 + kCloudMarch);
    if (t1 <= t0) return vec4(0.0, 0.0, 0.0, 1.0);
                                             
    float haze = exp(-t0 / 14000.0);
    if (haze < 0.01) return vec4(0.0, 0.0, 0.0, 1.0);

                                                                                
                                                                                     
    int steps = clamp(int((t1 - t0) / kCloudStep), 8, kCloudSteps);
    float big = (t1 - t0) / float(steps);
    float cosTheta = dot(dir, kSunDir);
                                                                                                    
    float phase = 3.0 * mix(henyeyGreenstein(cosTheta, -0.2), henyeyGreenstein(cosTheta, 0.65), 0.6);
    // Limit the forward scattering peak. Preserve the bright rim of a
    // thin cloud while retaining self-shadowing through its thick centre.
    phase /= 1. + .38 * phase;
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
                                                                             
                                                                             
                                                                              
            float refined = min(remaining, max(budgetStep, fineStep));
            if (refined < dt) {
                dt = refined;
                p = origin + dir * (t + offset * dt);
                density = cloudDensity(p, seconds, true, footprint, dark);
            }
        }


        density *= 1.0 - smoothstep(kCloudMarch - 700.0, kCloudMarch, t + offset * dt - t0);
        t += dt;
        if (density <= 0.0) {
            if (fine && ++empty > 4) fine = false;
            continue;
        }
        empty = 0;
                                                                                            
        float extinction = kCloudExtinction * (0.6 + 2.0 * dark);
        float sigma = extinction * density;
                                                                              
                                                                             
        float lightDark;
        float nearDensity = cloudDensity(p + kSunDir * 55.0, seconds, true, max(footprint, 14.0), lightDark);
        float farDensity = cloudDensity(p + kSunDir * 170.0, seconds, max(footprint, 45.0));
        float od = extinction * (density * 32.0 + nearDensity * 90.0 + farDensity * 138.0);
        float beer = mix(exp(-od), exp(-0.31 * od), 0.27);
        float powder = 1.0 - exp(-2.0 * sigma * 60.0);
        float h = (p.y - kCloudBase) / (kCloudTop - kCloudBase);
        vec3 ambient = sky * mix(0.08, 0.3, sqrt(h)) * (1.0 - 0.7 * dark);                               
        vec3 source = sun * beer * mix(1.0, powder, 0.5) * phase * (1.0 - 0.6 * dark) + ambient;
        float stepT = exp(-sigma * dt);
        light += transmittance * source * (1.0 - stepT);                             
        transmittance *= stepT;
    }


    if (farEnd > farStart && transmittance > 0.05) {
        const int steps = 20;
        float dt = (farEnd - farStart) / float(steps);
        for (int i = 0; i < steps && transmittance > 0.05; ++i) {
            float at = farStart + (float(i) + offset) * dt;
            float distanceInLayer = at - t0;
            float fade = smoothstep(kCloudMarch - 700.0, kCloudMarch, distanceInLayer) *
                         (1.0 - smoothstep(kCloudFarMarch - 2500.0, kCloudFarMarch, distanceInLayer));
            float dark;
            vec3 p = origin + dir * at;
            float density = cloudDensity(p, seconds, false, max(dt * 0.42, 0.004 * at), dark);
            if (density <= 0.0) continue;
            float extinction = kCloudExtinction * (0.6 + 2.0 * dark);
            float stepT = exp(-extinction * density * fade * dt);
            vec3 source = sun * phase * mix(0.65, 0.18, dark) + sky * 0.18;
            light += transmittance * source * (1.0 - stepT);
            transmittance *= stepT;
        }
    }
    // Compress only bright cloud radiance, before haze and composition
    // with the solar disc. Opacity stays independent of exposure.
    float brightness = dot(light,vec3(.2126,.7152,.0722)) / max(1. - transmittance,.001);
    float excess = max(0.,brightness - .85);
    light *= (.85 + excess / (1. + .39 * excess)) / (.85 + excess);
    return vec4(light * haze, 1.0 - haze * (1.0 - transmittance));
}

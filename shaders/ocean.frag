#version 460 core
#include "draw.glsl"
                                                                                       
                                                                                                  
                                                                                           
                                                                                           
                                                                              
#include "common.glsl"
#include "rain_rings.glsl"
#include "clouds.glsl"
#include "sea_swell.glsl"
#include "foreground_alpha.glsl"

layout(location = 0) in vec3 vWorldPos;

layout(binding = 2) uniform samplerCube uEnvMap;
layout(binding = 5) uniform sampler2D uSceneDepth;                          

#ifdef COAST_REFLECTIONS
#include "coast_reflection.glsl"
#endif

layout(location = 0, index = 0) out vec4 oColor;
#ifndef OCEAN_SINGLE_OUTPUT
layout(location = 0, index = 1) out vec4 oOpacity;
#endif

// Warm offshore provinces share the sky's continuous regional blend.
vec3 waterScatter(float warm, float sediment) {
    vec3 cold = mix(vec3(.003, .013, .018), vec3(.022, .027, .016), sediment);
    return mix(cold, vec3(.009, .052, .057), warm);
}

float hash2(ivec2 c) {                                              
    uint h = uint(c.x) * 0x8da6b343u ^ uint(c.y) * 0xd8163841u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return float(h) / 4294967296.0;
}



float anchoredNoise(vec2 local, int numerator, int denominator) {
    ivec2 scaled = ivec2(uRenderOrigin) * numerator;
    ivec2 base = scaled / denominator;
    vec2 p = (vec2(scaled-base*denominator) + local*float(numerator))/float(denominator);
    vec2 f = fract(p);
    ivec2 i = base + ivec2(floor(p));
    f = f * f * (3.0 - 2.0 * f);
    float a = hash2(i), b = hash2(i + ivec2(1, 0));
    float c = hash2(i + ivec2(0, 1)), d = hash2(i + ivec2(1, 1));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

                                                                                               
                                                         
vec2 waveSlope(vec2 p, vec2 dx, vec2 dy, float footprint, out float lost, out float compression) {
    vec2 slope = vec2(0.0);
    lost = uChopTotal;
    compression = 0.0;
    vec2 drift = 26.0 * (vec2(anchoredNoise(p,1,97), anchoredNoise(p + vec2(71.0,37.0)*89.0,1,89)) - 0.5);
    float gust = mix(0.65, 1.28, anchoredNoise(p - vec2(1.7,0.4)*uTime,1,58));
    for (int i = 0; i < kWaves; ++i) {
        vec4 w = uChop[i];
        float len = 2.0 * PI * 9.81 / (w.z * w.z);
        if (len <= 1.5 * footprint) break;
        float along = max(abs(dot(w.xy, dx)), abs(dot(w.xy, dy)));
        float fade = smoothstep(3.0, 7.0, 2.0 * PI / max(along, 1e-3));
        fade *= smoothstep(1.5, 3.0, len / footprint);
        lost -= w.w * fade;
        if (fade > 0.0) {
            float phase = dot(w.xy, p + drift) + uChopPhase[i/4][i%4];
            // Positive orbital convergence marks the advancing wave crest.
            compression += w.w * fade * sin(phase);
            slope += w.xy * (len / (2.0 * PI) * w.w * fade * cos(phase));
        }
    }
                                                                     
    for (int o = 0; o < 2; ++o) {
        float cell = o == 0 ? 9.0 : 3.5;
        float fade = smoothstep(2.0, 5.0, cell / footprint);
        vec2 q = p + cell*uTime*(o==0 ? vec2(.05,.03) : vec2(-.04,.07));
        const float e = .05;
        int divisor = o==0 ? 18 : 7;
        float c = anchoredNoise(q,2,divisor);
        vec2 g = vec2(anchoredNoise(q+vec2(cell*e,0),2,divisor)-c,
                      anchoredNoise(q+vec2(0,cell*e),2,divisor)-c)/e;
        slope += 0.05 * fade * g;
        lost += 0.05 * (1.0 - fade);
    }
    // Short, wind-driven capillary waves break up the mirror-like patches
    // between swells. Filter each scale separately as the footprint grows.
    for (int octave = 0; octave < 3; ++octave) {
        int frequency = octave == 0 ? 2 : octave == 1 ? 6 : 17;
        float scale = 1. / float(frequency);
        float weight = 1. - smoothstep(.3, 1.2, footprint / scale);
        if (weight <= 0.) break;
        vec2 q = p + .04 * drift - vec2(.62,.27) * (uTime * sqrt(scale));
        vec2 ripple = vec2(anchoredNoise(q, frequency, 1), anchoredNoise(q+17.3, frequency, 1)) - .5;
        slope += weight * vec2(.38, .29) * ripple;
    }
    compression *= gust;
    return slope * gust;
}

float wakeFoam(vec2 xz, float footprint) {
    if (any(lessThan(xz, uWakeBounds.xy)) || any(greaterThan(xz, uWakeBounds.zw))) return 0.0;
    float wake = 0.0;
    for (int i = 0; i < uWakeCount; ++i) {
        vec2 d = xz - uWake[i].xy, forward = uWake[i].zw;
        float age = uWakeData[i].x;
        float longitudinal = abs(dot(d, forward));
        float lateral = abs(dot(d, vec2(forward.y, -forward.x)));
        if (uWakeData[i].y < 0.0) {
            // Froth from the shoulders narrows at the feet, then disperses.
            float back = -dot(d, forward);
            if (back < -.86 || back > 2.45 || lateral > .64) continue;
            float extent = smoothstep(-.86, -.33, back) * (1.0 - smoothstep(.72, 2.45, back));
            vec2 p = xz + vec2(.07, -.11) * uTime;
            float eddy = anchoredNoise(p, 8, 1);
            float flecks = anchoredNoise(p + .035 * eddy, 42, 1);
            float width = .30 - .18 * smoothstep(.0, .9, back) + .13 * (eddy - .5);
            float edge = 1.0 - smoothstep(.015, .18 + footprint, abs(lateral - width));
            float bubbles = smoothstep(.36, .72, .6 * flecks + .4 * eddy);
            wake = max(wake, -.56 * uWakeData[i].y * extent * edge * (.1 + .9 * bubbles));
            continue;
        }
        float spread = 0.70 + 0.42 * age * uWakeData[i].y;
        float arm = 1.0 - smoothstep(0.13, 0.45 + footprint, abs(lateral - spread));
        float end = 1.0 - smoothstep(0.7, 2.8, longitudinal);
        wake = max(wake, 0.76 * uWakeData[i].y * arm * end * (1.0 - smoothstep(0.4, 5.0, age)));
    }
    return wake * (1.0 - smoothstep(0.75, 4.0, footprint));
}

                                                             
vec3 scenePosition() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    float d = texelFetch(uSceneDepth, px, 0).r;
    if (d <= 0.0) return vWorldPos - normalize(uCameraPos - vWorldPos) * 1e4;             
    vec2 uv = (vec2(px) + 0.5) / vec2(uSceneSize);
    vec4 h = uInvViewProj * vec4(uv * 2.0 - 1.0, d, 1.0);                                 
    return h.xyz / h.w;
}

void main() {
    vec2 world = vWorldPos.xz + uRenderOrigin;
    vec3 toCam = uCameraPos - vWorldPos;
    float dist = length(toCam);
    vec3 v = toCam / dist;
    float footprint = max(length(fwidth(vWorldPos.xz)), 1e-3);

    float lost, compression;
    vec2 dx = dFdx(vWorldPos.xz), dy = dFdy(vWorldPos.xz);
    vec2 s = waveSlope(vWorldPos.xz, dx, dy, footprint, lost, compression) + swellSlope(vWorldPos.xz, toCam.xz);
    if (uWeather.y > 0.) s += .13 * rainSlope(world, footprint, uTime);
    vec3 n = normalize(vec3(-s.x, 1.0, -s.y));
    float roughness = clamp(.13 + .34 * lost + .08 * uWeather.y, .13, .48);

                                                                                      
    vec3 scene = scenePosition();
    float thickness = max(length(scene - uCameraPos) - dist, 0.0);
    float depth = max(vWorldPos.y - scene.y, 0.0);
                                                                                       
    float distant = smoothstep(8.0, 36.0, footprint);
    vec2 local = vWorldPos.xz;
    float warm = uDaylight.w;
    float current = anchoredNoise(local - vec2(.37, .16) * uTime, 1, 46);
    float silt = smoothstep(.32, .94, .72 * current + .28 * anchoredNoise(local + s * 3., 1, 9));
    vec3 extinction = mix(vec3(.57, .33, .29) + silt * vec3(.19, .23, .42),
                          vec3(.32, .075, .06), warm);
    vec3 T = exp(-extinction * thickness) * (1.0 - distant);

                                                                                 
                                                                                           
    float grazing = 1.0 - smoothstep(0.02, 0.28, v.y);
    vec3 reflectionNormal = normalize(mix(n, vec3(0.0, 1.0, 0.0), (.36 + .42 * smoothstep(.35, 4.5, footprint)) * grazing));
    float cosView = clamp(dot(reflectionNormal, v), 0.0, 1.0);
    vec3 r = reflect(-v, reflectionNormal);
    float skyVisibility = mix(smoothstep(-0.15, 0.08, r.y), 1.0, grazing);
    r.y = 0.5 * (r.y + sqrt(r.y * r.y + 0.004));                                   
    float F = (0.02 + 0.98 * pow(1.0 - cosView, 5.0)) * mix(0.3, 1.0, skyVisibility);
    vec3 reflection = textureLod(uEnvMap, r, (roughness + 0.21 * grazing) * 6.0).rgb;

                                                                                   
                                                                                              
    vec3 h = normalize(kSunDir + v);
    float a = max(roughness * roughness, 0.025);
    float a2 = a * a;
    float NdotH = max(dot(n, h), 0.0), NdotL = max(dot(n, kSunDir), 0.0);
    float NdotV = max(dot(n, v), 0.0);
    float D = a2 / (PI * pow(NdotH * NdotH * (a2 - 1.0) + 1.0, 2.0));
    float cloud = (uDebugOff & 16u) != 0u ? 1.0 : cloudShadow(vec3(world.x, 0.0, world.y), uCloudTime);
    float masking = NdotL * sqrt(a2 + (1.0 - a2) * NdotV * NdotV)
                  + NdotV * sqrt(a2 + (1.0 - a2) * NdotL * NdotL);
    float sunF = 0.02 + 0.98 * pow(1.0 - clamp(dot(v, h), 0.0, 1.0), 5.0);
    float visible = smoothstep(0.0, 0.08, NdotV) * (1.0 - 0.8 * grazing);
    vec3 glint = kSunColor * kSunIlluminance * cloud * NdotL * D * sunF * visible / max(2.0 * masking, 1e-3);

                                                  
    vec3 light = kSunColor * kSunIlluminance * cloud * kSunDir.y + PI * skyRadiance(vec3(0.0, 1.0, 0.0));
    vec3 body = waterScatter(warm, silt) * light / PI;

                                                                                                
                                                                    
                                                                                             
    float coarse = anchoredNoise(local+vec2(uTime*(.15/1.3),0),13,10);
    float fine = anchoredNoise(local-vec2(0,uTime*(.2/4.1)),41,10);
    float grain = 0.6 * mix(coarse, 0.5, smoothstep(0.2, 0.7, footprint)) +
                  0.4 * mix(fine, 0.5, smoothstep(0.06, 0.2, footprint));
    float blur = min(.24, .5*fwidth(depth));
    float rim = 1.0 - smoothstep(.01, .045 + .13 * grain + blur, depth);


    // Break the shore wash into irregular tongues and bubble rafts.
    float froth = anchoredNoise(local - vec2(.53, .25) * uTime + .48 * s, 2, 5);
    // Keep the front attached to the coast while wind and smaller breakers
    // disrupt the bathymetric contours, especially on straight beaches.
    float phase = depth * 1.19 + uTime * .18 + .76 * current + .43 * froth
                + .19 * (grain - .5) + .09 * compression;
    float crest = abs(fract(phase-.45)-.5);
    float surf = (1. - smoothstep(.026, .174 + blur, crest)) * (1. - smoothstep(.45, 2.3, depth));
    surf *= (1. - smoothstep(.08, .24, blur)) * smoothstep(.14, .58, froth);
    float specks = mix(anchoredNoise(local + .12 * s - uTime * vec2(.21, .08), 14, 1), .5,
                       smoothstep(.02, .10, footprint));
    float lace = .44 * grain + .28 * froth + .28 * specks;
    float breakers = smoothstep(.42, .73, compression + .48 * (lace - .5) + .11 * uWeather.y);
    float bubbles = smoothstep(.36, .65, lace + .27 * (specks - .5));
    float spray = 1. - smoothstep(.11,.47,footprint);
    bubbles *= mix(1.,.52+.48*smoothstep(.22,.74,fine),spray);
    float foam = max(.62 * rim * smoothstep(.22, .61, lace),
                     bubbles * max(.84 * surf, .56 * breakers));
    foam *= 1. - smoothstep(.7, 3.2, footprint);
    if (uWakeCount > 0) foam = max(foam, wakeFoam(vWorldPos.xz, footprint) * smoothstep(0.2, 0.62, grain));
    vec3 foamColor = vec3(0.85) * (kSunColor * kSunIlluminance * cloud * max(dot(n, kSunDir), 0.0) +
                                   PI * skyRadiance(vec3(0.0, 1.0, 0.0))) / PI;

    vec3 water = F * reflection + glint + (1.0 - F) * body * (1.0 - T);
    vec3 through = (1.0 - F) * T;                                                  
    foam *= 1.0 - distant;
    vec3 color = mix(water, foamColor, foam);
    through *= 1.0 - foam;

                                           
    float fog = fogAmount(uCameraPos, vWorldPos);
    vec3 surface = nightLight(mix(color, fogRadiance(-v, dist), fog));
#ifdef COAST_REFLECTIONS
    // The scene sample is already lit. Replace the sky contribution
    // after grading, leaving whitecaps, glints and transmission intact.
    vec4 shore = coastalReflection(vWorldPos,r,dist,(1.-foam)*(1.-fog)*F);
    surface += (shore.rgb-nightLight(reflection))*shore.a;
#endif
    vec4 foreground = foregroundAlpha(ivec2(gl_FragCoord.xy), gl_FragCoord.z);

    // Let the last few centimetres of wash drain into the sand. A hard
    // opaque foam edge would outline each triangle of the shallow seabed.
    float wash = smoothstep(0., .022 + .066*froth + .024*grain, depth);
    surface *= wash;
    vec3 opacity = wash * (1.0 - (1.0 - fog) * through);
#ifdef OCEAN_SINGLE_OUTPUT
    float coverage = dot(opacity, vec3(.2126, .7152, .0722));
    oColor = vec4(surface * (1.0 - foreground.a) + foreground.rgb * coverage, coverage);
#else
    oColor = vec4(surface * (1.0 - foreground.a) + foreground.rgb * opacity, 1.0);
    oOpacity = vec4(opacity, 1.0);
#endif
}

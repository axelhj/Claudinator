#version 460 core
#include "draw.glsl"
                                                                                       
                                                                                                  
                                                                                           
                                                                                           
                                                                              
#include "common.glsl"
#include "clouds.glsl"
#include "sea_swell.glsl"
#include "foreground_alpha.glsl"

layout(location = 0) in vec3 vWorldPos;

layout(binding = 2) uniform samplerCube uEnvMap;
layout(binding = 5) uniform sampler2D uSceneDepth;                          

layout(location = 0, index = 0) out vec4 oColor;
#ifndef OCEAN_SINGLE_OUTPUT
layout(location = 0, index = 1) out vec4 oOpacity;
#endif

const vec3 kExtinction = vec3(0.32, 0.075, 0.06);                           
const vec3 kScatter = vec3(0.012, 0.045, 0.05);                                               

float hash2(ivec2 c) {                                              
    uint h = uint(c.x) * 0x8da6b343u ^ uint(c.y) * 0xd8163841u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return float(h) / 4294967296.0;
}

// Split integral render origins before scaling. Even at distant beaches
// the fractional samples keep the precision of the local cell.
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

                                                                                               
                                                         
vec2 waveSlope(vec2 p, vec2 dx, vec2 dy, float footprint, out float lost) {
    vec2 slope = vec2(0.0);
    lost = uChopTotal;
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
    vec2 uv = (vec2(px) + 0.5) / vec2(textureSize(uSceneDepth, 0));
    vec4 h = uInvViewProj * vec4(uv * 2.0 - 1.0, d, 1.0);                                 
    return h.xyz / h.w;
}

void main() {
    vec2 world = vWorldPos.xz + uRenderOrigin;
    vec3 toCam = uCameraPos - vWorldPos;
    float dist = length(toCam);
    vec3 v = toCam / dist;
    float footprint = max(length(fwidth(vWorldPos.xz)), 1e-3);

    float lost;
    vec2 dx = dFdx(vWorldPos.xz), dy = dFdy(vWorldPos.xz);
    vec2 s = waveSlope(vWorldPos.xz, dx, dy, footprint, lost) + swellSlope(vWorldPos.xz, toCam.xz);
    vec3 n = normalize(vec3(-s.x, 1.0, -s.y));
    float roughness = clamp(0.06 + 0.6 * lost, 0.06, 0.45);

                                                                                      
    vec3 scene = scenePosition();
    float thickness = max(length(scene - uCameraPos) - dist, 0.0);
    float depth = max(vWorldPos.y - scene.y, 0.0);
                                                                                       
    float distant = smoothstep(8.0, 36.0, footprint);
    vec3 T = exp(-kExtinction * thickness) * (1.0 - distant);

                                                                                 
                                                                                           
    float grazing = 1.0 - smoothstep(0.02, 0.28, v.y);
    vec3 reflectionNormal = normalize(mix(n, vec3(0.0, 1.0, 0.0), 0.94 * grazing));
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
    vec3 body = kScatter * light / PI;

                                                                                                
                                                                    
                                                                                             
    vec2 local = vWorldPos.xz;
    float coarse = anchoredNoise(local+vec2(uTime*(.15/1.3),0),13,10);
    float fine = anchoredNoise(local-vec2(0,uTime*(.2/4.1)),41,10);
    float grain = 0.6 * mix(coarse, 0.5, smoothstep(0.2, 0.7, footprint)) +
                  0.4 * mix(fine, 0.5, smoothstep(0.06, 0.2, footprint));
    float blur = min(.24, .5*fwidth(depth));
    float rim = 1.0 - smoothstep(0.0, .06+.1*grain+blur, depth);
    // A continuous crest on both sides of the wrap avoids a hard white
    // flash as a depth sample crosses the end of the breaking wave.
    float phase = depth*2.2 + uTime*.12 + .3*anchoredNoise(local,1,50);
    float crest = abs(fract(phase-.45)-.5);
    float surf = (1.-smoothstep(.02,.135+blur,crest))*(1.-smoothstep(.3,1.5,depth));
    surf *= (1.-smoothstep(.035,.18,blur))*smoothstep(.35,.65,anchoredNoise(local+uTime*.4,1,20));
    float foam = clamp(rim * smoothstep(0.2, 0.5, grain) + surf * smoothstep(0.4, 0.75, grain),
                       0.0, 1.0) * 0.9;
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
    vec4 foreground = foregroundAlpha(ivec2(gl_FragCoord.xy), gl_FragCoord.z);
    // The destination already includes the alpha layers. Apply water only to the uncovered portion.
    vec3 opacity = 1.0 - (1.0 - fog) * through;
#ifdef OCEAN_SINGLE_OUTPUT
    float coverage = dot(opacity, vec3(.2126, .7152, .0722));
    oColor = vec4(surface * (1.0 - foreground.a) + foreground.rgb * coverage, coverage);
#else
    oColor = vec4(surface * (1.0 - foreground.a) + foreground.rgb * opacity, 1.0);
    oOpacity = vec4(opacity, 1.0);
#endif
}

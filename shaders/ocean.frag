#version 460 core
#include "draw.glsl"
                                                                                       
                                                                                                  
                                                                                           
                                                                                           
                                                                              
#include "common.glsl"
#include "specular_filter.glsl"
#include "ground_grid.glsl"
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

vec3 waterScatter(float warm, float sediment) {
    vec3 cold = mix(vec3(.003,.019,.032),vec3(.024,.033,.021),sediment);
    return mix(cold,vec3(.009,.058,.068),warm);
}

#include "sea_noise.glsl"

                                                                                               
                                                         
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
            compression += w.w * fade * sin(phase);
            slope += w.xy * (len / (2.0 * PI) * w.w * fade * cos(phase));
        }
    }
                                                                     
    // As short crests disappear into a pixel, keep long broken fronts
    // instead of the repeating interference of two surviving sine waves.
    // The drift is anchored to the ocean across camera-origin changes.
    float openWater = smoothstep(1.3, 5.5, footprint);
    slope *= 1. - .43 * openWater;
    for (int o = 0; o < 4; ++o) {
        const ivec4 divisors = ivec4(93, 39, 18, 7);
        const vec4 weights = vec4(.047, .076, .055, .05);
        int divisor = divisors[o];
        float cell = .5 * float(divisor);
        float fade = smoothstep(1.4, 4.4, cell / footprint);
        if (fade <= 0.) break;
        vec2 speed = vec2(.69, .31) + vec2(.22 * float(o), o % 2 == 0 ? -.38 : .48);
        vec2 q = p + drift * (.26 + .21 * float(o)) - speed * (sqrt(cell) * uTime);
        vec2 gradient = anchoredField(q, 2, divisor).yz;
        slope += weights[o] * fade * gradient;
    }
    lost += .05 * (2. - smoothstep(2., 5., 9. / footprint) - smoothstep(2., 5., 3.5 / footprint));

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

#include "wake_foam.glsl"

float wakeFoam(vec2 xz, float footprint, float turbulence, float grain) {
    if (any(lessThan(xz, uWakeBounds.xy)) || any(greaterThan(xz, uWakeBounds.zw))) return 0.0;
    float wake = 0.0;
    for (int i = 0; i < uWakeCount; ++i) {
        vec2 d = xz - uWake[i].xy, forward = uWake[i].zw;
        float age = uWakeData[i].x;
        float longitudinal = dot(d, forward);
        float lateral = abs(dot(d, vec2(forward.y, -forward.x)));
        if (uWakeData[i].y < 0.0) {
            float back = -longitudinal;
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
        if (abs(longitudinal)>=2.8 || lateral>=5.) continue;
        wake=max(wake,sternFoam(longitudinal,lateral,age,uWakeData[i].y,footprint,turbulence,grain));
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
    if (uWeather.y > 0.) s += .13 * rainSlope(ivec2(uRenderOrigin),vWorldPos.xz,footprint,uTime);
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
    // The environment map is baked before the weather changes. Draw
    // the same storm gradient as the sky through the old cloud gaps.
    if (uWeather.z>.001)
        reflection=mix(reflection,overcastRadiance(r.y),.74*uWeather.z);

                                                                                   
                                                                                              
    vec3 h = normalize(kSunDir + v);
    float a = specularAlpha(roughness,specularFootprint(dFdx(n),dFdy(n)));
    float a2 = a * a;
    float NdotH = max(dot(n, h), 0.0), NdotL = max(dot(n, kSunDir), 0.0);
    float NdotV = max(dot(n, v), 0.0);
    float D = distributionGGX(NdotH,a);
    float cloud = (uDebugOff & 16u) != 0u ? 1.0 : cloudShadow(vec3(world.x, 0.0, world.y), uCloudTime);
    float masking = NdotL * sqrt(a2 + (1.0 - a2) * NdotV * NdotV)
                  + NdotV * sqrt(a2 + (1.0 - a2) * NdotL * NdotL);
    float sunF = 0.02 + 0.98 * pow(1.0 - clamp(dot(v, h), 0.0, 1.0), 5.0);
    float visible = smoothstep(0.0, 0.08, NdotV) * (1.0 - 0.8 * grazing);
    vec3 glint = kSunColor * kSunIlluminance * cloud * NdotL * D * sunF * visible / max(2.0 * masking, 1e-3);

                                                  
    vec3 skyLight=PI*skyRadiance(vec3(0.,1.,0.));
    vec3 light=kSunColor*kSunIlluminance*cloud*kSunDir.y+skyLight;
    // Light returns from a sandy shelf through a layer of water twice
    // its depth. Reuse transmission so it disappears at grazing angles.
    float shelf = T.g*T.b*(1.-silt)*(1.-grazing);
    vec3 body = (waterScatter(warm,silt)+vec3(.013,.079,.063)*shelf)*light/PI;

                                                                                                
                                                                    
                                                                                             
    float coarse = footprint < .7 ? anchoredNoise(local+vec2(uTime*(.15/1.3),0),13,10) : .5;
    float fine = footprint < .47 ? anchoredNoise(local-vec2(0,uTime*(.2/4.1)),41,10) : .5;
    float grain = 0.6 * mix(coarse, 0.5, smoothstep(0.2, 0.7, footprint)) +
                  0.4 * mix(fine, 0.5, smoothstep(0.06, 0.2, footprint));
    float blur = min(.24, .5*fwidth(depth));
    float rim = 1.0 - smoothstep(.01, .045 + .13 * grain + blur, depth);


    float froth = anchoredNoise(local - vec2(.53, .25) * uTime + .48 * s, 2, 5);
    float phase = depth * 1.19 + uTime * .18 + .76 * current + .43 * froth
                + .19 * (grain - .5) + .09 * compression;
    float crest = abs(fract(phase-.45)-.5);
    float surf = (1. - smoothstep(.026, .174 + blur, crest)) * (1. - smoothstep(.45, 2.3, depth));
    surf *= (1. - smoothstep(.08, .24, blur)) * smoothstep(.14, .58, froth);
    float specks = footprint < .10 ? mix(anchoredNoise(local + .12 * s - uTime * vec2(.21, .08), 14, 1),
                                       .5, smoothstep(.02, .10, footprint)) : .5;
    float lace = .44 * grain + .28 * froth + .28 * specks;
    float breakers = smoothstep(.42, .73, compression + .48 * (lace - .5) + .11 * uWeather.y);
    float bubbles = smoothstep(.36, .65, lace + .27 * (specks - .5));
    float spray = 1. - smoothstep(.11,.47,footprint);
    bubbles *= mix(1.,.52+.48*smoothstep(.22,.74,fine),spray);
    float foam = max(.66 * rim * smoothstep(.22, .61, lace),
                     bubbles * max(.88 * surf, .69 * breakers));
    foam *= 1. - smoothstep(.7, 3.2, footprint);
    if (uWakeCount > 0 && footprint < 4.) foam = max(foam, wakeFoam(vWorldPos.xz,footprint,froth,specks) * smoothstep(0.2, 0.62, grain));
    vec3 foamColor=vec3(.85)*(kSunColor*kSunIlluminance*cloud*NdotL+skyLight)/PI;

    vec3 water = F * reflection + glint + (1.0 - F) * body * (1.0 - T);
    vec3 through = (1.0 - F) * T;                                                  
    foam *= 1.0 - distant;
    vec3 color = mix(water, foamColor, foam);
    through *= 1.0 - foam;

                                           
    float fog = fogAmount(uCameraPos, vWorldPos);
    vec3 surface = nightLight(mix(color, fogRadiance(-v, dist), fog));
#ifdef COAST_REFLECTIONS
    vec4 shore = coastalReflection(vWorldPos,r,dist,(1.-foam)*(1.-fog)*F);
    surface += (shore.rgb-nightLight(reflection))*shore.a;
#endif
    vec4 foreground = foregroundAlpha(ivec2(gl_FragCoord.xy), gl_FragCoord.z);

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

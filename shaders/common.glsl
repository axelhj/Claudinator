                                                                                 
                                                                        

const float PI = 3.14159265;

#include "daylight.glsl"

                                                                                        
                            
#define kSunDir (uKeyLight.xyz)
#define kSunColor mix(vec3(1.,.51,.25),vec3(1.,.95,.85),max(uDaylight.y,smoothstep(.04,.44,uSunDisk.y)))
#define kSunIlluminance (7.0 * uKeyLight.w * smoothstep(0.,.1,abs(uSunDisk.y)) * (1.0 - .78 * uWeather.z))

                                                                          
const float kTurbidity = 3.0;
const float kSkyScale = 0.063;
const vec3 kGroundAlbedo = vec3(0.14, 0.14, 0.11);                                      

const float kFogDensity = 1.9e-4;
const float kFogFalloff = 1.0 / 150.0;                                          

const float kExposure = 0.85;                                                           

const float kMaterialTile = 2.0;                                                             

                                                                                  
vec3 perez(float cosTheta, float gamma, float cosGamma) {
    const float T = kTurbidity;
    vec3 A = vec3(0.1787, -0.0193, -0.0167) * T + vec3(-1.4630, -0.2592, -0.2608);
    vec3 B = vec3(-0.3554, -0.0665, -0.0950) * T + vec3(0.4275, 0.0008, 0.0092);
    vec3 C = vec3(-0.0227, -0.0004, -0.0079) * T + vec3(5.3251, 0.2125, 0.2102);
    vec3 D = vec3(0.1206, -0.0641, -0.0441) * T + vec3(-2.5771, -0.8989, -1.6537);
    vec3 E = vec3(-0.0670, -0.0033, -0.0109) * T + vec3(0.3703, 0.0452, 0.0529);
    return (1.0 + A * exp(B / cosTheta)) * (1.0 + C * exp(D * gamma) + E * cosGamma * cosGamma);
}

                                                                                               
                                                                                             
                          
vec3 overcastRadiance(float altitude) {
    return mix(vec3(.90,.95,1.04),vec3(.30,.39,.53),sqrt(clamp(altitude,0.,1.)));
}

vec3 skyRadiance(vec3 dir) {
    const float T = kTurbidity;
    float directional=smoothstep(0.,.16,abs(uSunDisk.y));
    float altitude=mix(.115,kSunDir.y,directional);
    float thetaS = acos(altitude);
    float chi = (4.0 / 9.0 - T / 120.0) * (PI - 2.0 * thetaS);
    float Yz = (4.0453 * T - 4.9710) * tan(chi) - 0.2155 * T + 2.4192;
    vec4 th = vec4(thetaS * thetaS * thetaS, thetaS * thetaS, thetaS, 1.0);
    float xz = T * T * dot(vec4(0.00166, -0.00375, 0.00209, 0.0), th) +
               T * dot(vec4(-0.02903, 0.06377, -0.03202, 0.00394), th) +
               dot(vec4(0.11693, -0.21196, 0.06052, 0.25886), th);
    float yz = T * T * dot(vec4(0.00275, -0.00610, 0.00317, 0.0), th) +
               T * dot(vec4(-0.04214, 0.08970, -0.04153, 0.00516), th) +
               dot(vec4(0.15346, -0.26756, 0.06670, 0.26688), th);

    float cosTheta = max(dir.y, 0.01);
    float cosGamma = mix(dir.y*altitude,clamp(dot(dir,kSunDir),-1.,1.),directional);
    vec3 Yxy = vec3(Yz, xz, yz) * perez(cosTheta, acos(cosGamma), cosGamma) /
               perez(1.0, thetaS, altitude);

                                 
    float Y = Yxy.x * kSkyScale;
    vec3 XYZ = vec3(Yxy.y / Yxy.z * Y, Y, (1.0 - Yxy.y - Yxy.z) / Yxy.z * Y);
    const mat3 toRgb = mat3(3.2406, -0.9689, 0.0557,
                            -1.5372, 1.8758, -0.2040,
                            -0.4986, 0.0415, 1.0570);
    vec3 rgb = max(toRgb * XYZ, vec3(0.0));
                                                                           
    // Scatter warm light toward a low sun. Keep the opposite horizon
    // cool so distant terrain and the sky converge to the same colour.
    float haze = 1.0 - smoothstep(0.0, .32, cosTheta);
    float amber = (1. - smoothstep(.095, .49, altitude)) * max(0., cosGamma);
    vec3 horizon = mix(vec3(.76, .98, 1.19), vec3(1.23, .95, .74), amber);
    vec3 clearSky = mix(rgb * vec3(.90, 1., 1.07), horizon * Y, .46 * haze);
    // Clear air deepens the low sky behind distant terrain. Use the
    // same radiance for fog, reflections and sky to keep the horizon
    // continuous. Leave the sun halo and warm twilight untouched.
    float clarity=(1.-uSkyGlow)*smoothstep(.24,.54,uSunDisk.y)*(1.-smoothstep(.10,.60,uWeather.z));
    float lowSky=(1.-smoothstep(.04,.40,cosTheta))*(1.-smoothstep(.72,.96,cosGamma));
    clearSky*=mix(vec3(1.),vec3(.58,.87,1.08),clarity*lowSky);
    return mix(clearSky,overcastRadiance(cosTheta),uWeather.z);
}

                                                                            
vec3 groundRadiance() {
    vec3 irradiance = kSunColor * kSunIlluminance * kSunDir.y + PI * skyRadiance(vec3(0, 1, 0));
    return kGroundAlbedo / PI * irradiance;
}

                                                                             
                                                                        
float fogAmount(vec3 camPos, vec3 worldPos) {
    vec3 d = worldPos - camPos;
    float dist = length(d);
    float dy = abs(d.y) * kFogFalloff;
                                                                                          
    float mean = dy < 1e-4 ? 1.0 - 0.5 * dy : (1.0 - exp(-dy)) / dy;
    float low = kFogDensity * exp(-kFogFalloff * min(camPos.y, worldPos.y)) * mean;
    float high = 7.3e-5 * exp(-max(0.5 * (camPos.y + worldPos.y), 0.0) / 1700.0);
    float storm = max(uWeather.y, uWeather.w);
    float veil = (uWeather.z * .65 + storm * 2.8) * (1. - smoothstep(1200., 3300., camPos.y));
    float optical = (low + high) * (1. + veil) * max(dist - mix(220., 42., storm), 0.);
    return 1.0 - exp(-optical);
}

vec3 fogRadiance(vec3 dir, float distance) {
    const vec3 blue = vec3(0.73, 0.94, 1.26);
    float tint = smoothstep(450.0, 3300.0, distance) * (1.0 - smoothstep(18000.0, 65000.0, distance));
    // Grey air below a cloud deck is darker than the open horizon.
    // Converge to the sky at long range to avoid a band at the skyline.
    float overcast = smoothstep(.16,.78,uWeather.z) * (1.-smoothstep(11000.,42000.,distance));
    return skyRadiance(dir) * mix(vec3(1.0), blue, tint * (1. - uWeather.z))
           * mix(vec3(1.), vec3(.56,.59,.65), overcast);
}

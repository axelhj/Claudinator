#version 460 core
#include "draw.glsl"
#include "woodland_shade.glsl"
#include "daylight.glsl"
#include "tree_view.glsl"
#include "grass_grade.glsl"
#include "distant_forest.glsl"
                                                              

layout(location = 0) in vec3 aPos;
layout(location = 1) in uint aNormalMaterial;                                                  
layout(location = 2) in vec2 aUv;                                   
layout(location = 3) in vec3 aColor;                                     
layout(location = 5) in uint aWindowId;                     
                                                                                                
#ifdef PBR_INSTANCED
layout(location = 6) in vec4 iPosYaw;
layout(location = 7) in vec4 iTintScale;
#endif
#ifdef PBR_GPU_SKIN
#include "skin.glsl"
#endif

invariant gl_Position;                                                                    

                                                                                          
                                                                                              
                                                                        
                                                                                               
                                                                                             
                                    
layout(location = 7) flat out int vMiddlePhase;
#include "bend.glsl"

layout(location = 0) out vec3 vWorldPos;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec2 vUv;
layout(location = 3) out vec3 vColor;
layout(location = 4) flat out uint vMaterial;
layout(location = 5) flat out uint vWindowId;
layout(location = 6) flat out float vFade;
layout(location = 8) flat out uint vTransitionId;
layout(location = 9) out float vPineCover;
layout(location = 10) out float vTerrainDelta;

                                              
#include "packed_normal.glsl"

// Aggregate rides the belts at 1.5 m/s, then falls from the chutes.
// A whole number of texture repeats keeps the clock wrap invisible.
vec2 quarryFlow(vec2 uv,uint layer,uint tag,float seconds) {
    if ((layer==11u || layer==12u) && (tag==0x514d0001u || tag==0x514d0002u))
        uv.y -= mod(seconds,256.) * (tag==0x514d0001u ? 1.5 : 4.5);
    return uv;
}

void main() {
    vTerrainDelta = 0.;
    vTransitionId = 0u;
    vWindowId = aWindowId;
#ifdef PBR_TREE_ATLAS
    const uint aMaterial = 18u;
#elif defined(PBR_BARK)
    const uint aMaterial = 17u;
#elif defined(PBR_LEAVES)
    const uint aMaterial = 16u;
#else
    uint aMaterial = aNormalMaterial >> 24;
#endif
    vec3 pos = aPos, normal = octNormal(aNormalMaterial), color = aColor;
    if (aMaterial == 2u && (aWindowId >> 24u) == 0x56u && uLobbyWindow.zw != vec2(0.)) {
        float id = float(aWindowId & 0xffffffu);
        if (uLobbyWindow.x == id || uLobbyWindow.x == -1. - id) {
            gl_Position = vec4(2.,0.,0.,1.);
            return;
        }
    }
    vUv = quarryFlow(aUv,aMaterial,aWindowId,uCloudTime);
#ifdef PBR_TREE_ATLAS
    // See tree_atlas.hpp. Every template uses the same side and top
    // indices. Recover this instance's original frame before rotation.
    float root=float(gl_InstanceIndex);
    int m=root>=uAtlasFrames[7*4+3].w ? 8 : 0;
    if (root>=uAtlasFrames[(m+3)*4+3].w) m+=4;
    if (root>=uAtlasFrames[(m+1)*4+3].w) m+=2;
    if (root>=uAtlasFrames[m*4+3].w) ++m;
    vec4 profile=uAtlasFrames[m*4], uv=uAtlasFrames[m*4+1], top=uAtlasFrames[m*4+2];
    bool right=aUv.x>.5, high=aUv.y>.5;
    vWindowId=uint(2*m)|(aWindowId&1u);
    if ((aWindowId&1u)==0u) {
        float width=uMidTree ? top.x : high ? profile.y : -profile.x;
        pos=vec3(right ? width : -width,high ? profile.w : profile.z,0.);
        vUv.x=uMidTree ? float(right) : high ? (right ? uv.z : uv.w) : right ? uv.y : uv.x;
        color=uAtlasFrames[m*4+3].xyz;
    } else pos=vec3(right ? top.x : -top.x,top.y,high ? -top.x : top.x);
#endif
    if (aMaterial==16u && aWindowId==kForestCrowns) {
        if ((uDebugOff & (kNoDistantForest|64u))!=0u) {
            gl_Position=vec4(2.,0.,0.,1.);
            return;
        }
        pos.y -= max(0.,aUv.y);
        if (color.x<.01) {
            // Tropical strips carry their signed half width. Pivot about
            // the planted root so a broad crown never disappears edge-on.
            pos.xz -= vec2(normal.z,-normal.x)*aUv.x;
            vec2 view=(uEye-uOffset-pos).xz;
            normal=vec3(view.x,0.,view.y)*inversesqrt(max(.001,dot(view,view)));
            vUv=step(vec2(0.),aUv);
            float rise=crownScale(pos+uOffset,0.);
            pos.xz += vec2(normal.z,-normal.x)*aUv.x;
            pos.y += max(0.,aUv.y)*rise;
            if (abs(aUv.y)>28.) color.y=.72+.28*color.y;
        } else {
            bool front = dot(normal.xz,(uEye-uOffset-pos).xz)>=0.;
            vUv.y = front==(aUv.y>0.) ? 1. : 0.;
            pos.y += vUv.y*abs(aUv.y)*crownScale(pos+uOffset,color.x);
        }
    }
    if (aMaterial == 0u && (aWindowId & ~4u) != 0x514d0000u) {
        if ((aWindowId >> 28u) == 6u) {
            if (uTerrainMorph >= 0.) {
                vTerrainDelta = (float((aWindowId>>16u)&4095u)-2048.) / 32.;
                pos.y += vTerrainDelta * uTerrainMorph;
                vec2 t = (vec2((aWindowId>>8u)&255u,aWindowId&255u)-128.)/127.;
                vec3 parent = vec3(2.*t.x,1.-dot(t,t),2.*t.y)/(1.+dot(t,t));
                normal = normalize(mix(normal,parent,uTerrainMorph));
            }
        } else if (aWindowId != 0u) {
            float proxy = max(uFieldProxyWeight, smoothstep(600., 1750., length(uEye - uOffset - pos)));
            color = mix(color, unpackUnorm4x8(aWindowId).rgb * 4.0, proxy);
        }
        vWindowId = 0u;
    }
    vFade = uFade;
    vMiddlePhase = 0;
    #ifdef PBR_GPU_SKIN
    if (skinned()) {
        skin(pos, normal, aMaterial == 20u);                                           
        #ifndef PBR_CHARACTER_SKIN
        if (aMaterial == 19u) color *= skinTint();
        #endif
    }
    #endif
    #ifdef PBR_INSTANCED
    if (uInstanced) {
        if (uTreeStream.y != 0.0) {
            uvec2 seed = floatBitsToUint(iPosYaw.xz);
            uint hash = seed.x * 0x9e3779b9u ^ seed.y * 0x85ebca6bu;
            hash ^= hash >> 16;
            hash *= 0x7feb352du;
            float rank = float(hash >> 8) * (1.0 / 16777216.0);
            if ((uTreeStream.y > 0.0) != (rank < uTreeStream.x)) {
                gl_Position = vec4(2.0, 0.0, 0.0, 1.0);
                return;
            }
        }
        #if !defined(PBR_LEAVES) && !defined(PBR_TREE_ATLAS) && !defined(PBR_BARK)
        if (uFadeMode == 6 || uFadeMode == 7) {
            bool scorch = uFadeMode == 7;
            vWorldPos = iPosYaw.xyz + uOffset;
            vMaterial = 18u;
            float radius = uFadeRange.x * iTintScale.w;
            vec3 ray = vWorldPos-uEye;
            float dist = length(ray);
            float strength = 1.-max(smoothstep(1800.,2800.,dist),
                smoothstep(3250.*uDrawDistanceScale,4200.*uDrawDistanceScale,dist));
            if (strength<=.001) {
                gl_Position=vec4(2.,0.,0.,1.);
                return;
            }
            float limit=uShadowFar[kCascades-1];
            float blend=scorch ? -1. : smoothstep(.85*limit,limit,dot(ray,uCameraForward));
            vec2 shift=scorch ? iTintScale.xy : -uFacing.xz/uFacing.y*(1.68*radius);
            vTransitionId=0x80000002u;
            vUv=vec2(radius,blend);
            vPineCover=0.;
            vColor=vec3(shift,strength*uFadeRange.y);
            vec4 p = uViewProj * vec4(vWorldPos,1.);
            mat4 rows = transpose(uViewProj);
            vec3 horizontal = vec3(length(rows[0].xz),length(rows[1].xz),length(rows[3].xz));
            vec3 vertical = abs(vec3(rows[0].y,rows[1].y,rows[3].y));
            vec3 contact = radius * (horizontal + (scorch ? 1. : .38) * vertical);
            vec3 lo = -contact, hi = contact;
            if (blend>0.) {
                if ((uDebugOff&32769u)==0u && dist < 2.*limit+2.*radius) {
                    vec3 ring=radius*(kWoodlandRadius*horizontal+1.06*vertical);
                    lo=-ring;
                    hi=ring;
                }
                float reach = 1.66 + .48*smoothstep(320.,680.,dist);
                vec3 penumbra = radius * (reach*horizontal + .92*vertical);
                vec3 offset = (uViewProj * vec4(shift.x,0.,shift.y,0.)).xyw;
                lo = min(lo,offset-penumbra);
                hi = max(hi,offset+penumbra);
            }
            float nearW = max(.08,p.w+lo.z);
            vec2 corner = aUv*2.-1.;
            vec2 bounds = p.xy + mix(lo.xy,hi.xy,aUv);
            vec2 denom = mix(vec2(max(.08,p.w+hi.z)),vec2(nearW),greaterThan(corner*bounds,vec2(0)));
            gl_Position = vec4(bounds/denom,clamp(p.z/nearW,0.,1.),1.);
            if (p.w+hi.z < 0.) gl_Position = vec4(2.,0.,0.,1.);
            return;
        }
        for (int i = 0; i < uHiddenSlotCount; ++i) {
            if (distance(iPosYaw.xyz + uOffset, uHiddenSlots[i].xyz) < 0.4) {
                gl_Position = vec4(2.0, 0.0, 0.0, 1.0);
                return;
            }
        }
        #endif
        vec3 lodDelta = uEye - iPosYaw.xyz - uOffset;
        if (uTransitionSide < 0) {
            lodDelta += uTreeViewer.xyz;
            if (uTreeViewer.w > 0.) {
                lodDelta.y -= clamp(lodDelta.y,0.,uTreeViewer.w*iTintScale.w);
            } else lodDelta.y = uCrownFlight * max(abs(lodDelta.y),uNearTreeFade.y);
        }
        if (aMaterial==17u && uTransitionSide<0 && (uDebugOff&128u)==0u) {
            float amount=1.-smoothstep(7.,10.,length(lodDelta));
            vWindowId |= uint(round(255.*amount))<<8u;
        }
        uvec3 key = floatBitsToUint(iPosYaw.xyz + uOffset);
        uint id = key.x * 0x9e3779b9u ^ key.z * 0x85ebca6bu ^ key.y;
        vTransitionId = (id & 0x7fffffffu) | 1u;
        if (uFadeRange.y > 0.0) {
            float d = length(lodDelta);
            vFade = 1.0 - smoothstep(uFadeRange.x, uFadeRange.y, d);
            if (uFadeMode == 5) {
                float incoming = smoothstep(uNearTreeFade.x, uNearTreeFade.y, d);
                vMiddlePhase = incoming < 1.0 ? 1 : 0;
                vFade *= incoming;
            }
            bool singleFade=uTransitionSide<0;
#ifdef PBR_LEAVES
            // A stable shrub also has just one fade. During a cell transition
            // the opacity product still needs the ordinary fragment test.
            singleFade=singleFade || (uCellOpacity==1. && uFarOpacity==1. && uFarTileLevel<0);
#endif
            if (singleFade && aMaterial != 18u) {
                float opacity = uFadeMode == 2 ? 1.0 - vFade : vFade;
                if ((uAlphaPass && (opacity >= .999 || (uFadeMode == 5 && vMiddlePhase != uAlphaPhase))) ||
                    (!uAlphaPass && opacity < .999)) {
                    gl_Position = vec4(2.0, 0.0, 0.0, 1.0);
                    return;
                }
            }
            if ((uFadeMode == 5 && vFade <= 0.0) || ((uFadeMode == 1 || uFadeMode == 3) && vFade <= 0.0) || ((uFadeMode == 2 || uFadeMode == 4) && vFade >= 1.0)) {
                gl_Position = vec4(2.0, 0.0, 0.0, 1.0);
                return;
            }
        }
        vec2 axis;
        bool grassCard = aMaterial == 16u && (aWindowId & 15u) == 11u;
        if (aMaterial == 18u && uFadeMode==0) {
            // A group may span the elevation fade even if a particular tree
            // cannot. Reject its redundant alpha draw before sampling the atlas.
            vec3 ray = uEye-iPosYaw.xyz-uOffset;
            float radius = 18.*iTintScale.w;
            bool below = 1.733*max(0.,ray.y+iTintScale.w) + radius < length(ray.xz);
            if (below && ((aWindowId&1u)!=0u ||
                (uAlphaPass && length(ray)+radius+45.*iTintScale.w < 3250.*uDrawDistanceScale))) {
                gl_Position=vec4(2.,0.,0.,1.);
                return;
            }
        }
        if (aMaterial == 18u && (aWindowId & 1u) == 0u) {
            // Keep the side planes parallel through their planted roots.
            // Turning each crown towards the eye independently makes cards
            // intersect and switches atlas slices as a car drives past.
            vec2 facing = -uCameraForward.zx;
            axis = dot(facing,facing) > 1e-10 ? normalize(facing) : vec2(1.,0.);
            vWindowId |= treeView(atan(axis.y,axis.x) - iPosYaw.w,color);
            color = vec3(1);
        } else axis = vec2(cos(iPosYaw.w), sin(iPosYaw.w));
        if (grassCard) vWindowId ^= (floatBitsToUint(iPosYaw.w) * 0x9E3779B1u) & 0x0FFFFF00u;
        mat2 turn = mat2(axis.x, -axis.y, axis.y, axis.x);
        float scale = iTintScale.w;
        if (aMaterial==20u && (aWindowId&0xffff0000u)==0x53440000u) {
            vUv.x=iTintScale.x;
            vUv.y*=iTintScale.z*iTintScale.w;
            vWindowId=0x53440000u|uint(iTintScale.y);
            pos.xz*=iTintScale.z;
            normal.y*=iTintScale.z;
        }
        #if !defined(PBR_LEAVES) && !defined(PBR_TREE_ATLAS) && !defined(PBR_BARK)
        if (uParkedCar) {
            float packedTilt = scale*16777216.;
            vec2 angle = (vec2(mod(packedTilt,4096.),floor(packedTilt/4096.))-2048.)/2048.;
            vec2 c = cos(angle), s = sin(angle);
            mat2 roll = mat2(c.y,s.y,-s.y,c.y), pitch = mat2(c.x,s.x,-s.x,c.x);
            pos.xy = roll * pos.xy;
            pos.yz = pitch * pos.yz;
            normal.xy = roll * normal.xy;
            normal.yz = pitch * normal.yz;
            scale = 1.0;
        }
        #endif
        float rise=0.;
        if (grassCard) {
            vec2 band = aPos.z == 0. && uPlantVisibility.y > 0. ? uPlantVisibility : vec2(32.,49.);
            if ((aWindowId & 16u) != 0u) band = vec2(10.,17.);
            if ((aWindowId & 64u) != 0u) band = vec2(13.,25.);
            float dist = length(uEye-iPosYaw.xyz-uOffset);
            if (dist >= band.y) {
                gl_Position = vec4(2.,0.,0.,1.);
                return;
            }
            float fade = 1. - smoothstep(band.x,band.y,dist);
            pos.xz = grassScatter(pos.xz,aUv.x,vWindowId);
            pos.y *= scale * (1. - smoothstep(.08,.86,uWeather.x)) * fade;
            // Keep the roots fixed while a coherent gust moves the
            // tips. The period divides a terrain cell in both axes.
            float gust = dot(iPosYaw.xz,vec2(.392699,.687223));
            float phase = float(vWindowId >> 16u) * .00105;
            float drift = sin(1.7*uCloudTime + gust + .42*phase);
            vec2 breeze = vec2(.15,.06) * drift + vec2(.048,.09)*sin(2.35*uCloudTime+phase);
            pos.xz += transpose(turn)*breeze * max(0.,pos.y);
            color *= mix(vec3(.84,.9,.93),vec3(1.19,1.12,.84),aUv.y);
            rise=grassRise(iTintScale.rb,turn*pos.xz);
            pos.y+=rise;
            scale = 1.;
        }
        if (!grassCard && uPlantVisibility.y > 0) scale *= 1 - smoothstep(uPlantVisibility.x, uPlantVisibility.y, length(uEye - iPosYaw.xyz - uOffset));
        bool crop = aMaterial == 16u && (aWindowId & 32u) != 0u;
        if (crop) {
            scale *= 1.0 - smoothstep(160.0, 250.0, length(uEye - iPosYaw.xyz - uOffset));
            pos.y *= 1. - smoothstep(.08,.86,uWeather.x);
        }
        if (aMaterial == 16u && !crop && ((aWindowId & 15u) == 4u || (aWindowId & 128u) != 0u))
            scale *= 1.0 - smoothstep(10.0, 18.0, length((uEye - iPosYaw.xyz - uOffset).xz));
        pos = bend(vec3(turn * pos.xz, pos.y).xzy * scale + iPosYaw.xyz, iPosYaw.xyz,rise);
        normal = vec3(turn * normal.xz, normal.y).xzy;
        if (aMaterial==18u && (aWindowId&1u)!=0u) normal=vec3(axis.x,0.,axis.y);
                                                                                              
                                                                       
        if (aMaterial != 5u && aMaterial != 9u && aMaterial != 10u && aMaterial != 20u && aMaterial < 27u)
            color *= iTintScale.rgb;
        if (uAutumnCrown && (aMaterial==16u || aMaterial==18u)) {
            uvec2 seed=floatBitsToUint(iPosYaw.xz);
            uint id=(seed.x*0x85ebca77u)^(seed.y*0xc2b2ae3du)^floatBitsToUint(iPosYaw.w);
            float stage=float((id^(id>>16u))&65535u)/65535.;
            vec3 gold=vec3(1.11,1.96,.79);
            vec3 red=vec3(1.23,.56,.63);
            vec3 russet=vec3(.46,.51,.73);
            vec3 hue=mix(gold,red,smoothstep(.15,.55,stage));
            color*=mix(hue,russet,smoothstep(.56,.91,stage));
        }
        if (aMaterial == 27u) {                                                           
            uvec3 b = floatBitsToUint(iPosYaw.xyz);
            vWindowId ^= ((b.x * 0x9E3779B1u) ^ (b.z * 0x85EBCA77u) ^ b.y) & ~15u;
        }
    }
    #endif
    vWorldPos = (uModel * vec4(pos, 1.0)).xyz + uOffset;
    vNormal = normalize(mat3(uModel) * normal);
    float pine = aMaterial == 0u ? floor(aUv.x * .5) : 0.;
    vUv.x -= pine * 2.;
    vPineCover = pine / 32.;
    // Burn ages use this otherwise idle varying on tagged matte surfaces.
    // Reconstruct physical UVs in model space so ash stays on a moving wreck.
    if ((aMaterial==19u || aMaterial==20u) && (aWindowId&0xfffc0000u)==0x53440000u) {
        bool wood=(aWindowId&0x30000u)==0u;
        float age=wood ? (vUv.x<0. ? -1. : uFireTime-vUv.x) : uBurnAge;
        vPineCover=age<0. ? 8192. : min(age,8192.);
        vec3 axis=abs(normal), local=wood ? pos : aPos;
        if (wood && aUv.y>=0.) vUv=vec2(vUv.y,local.y);
        else if (axis.y>max(axis.x,axis.z)) vUv=local.xz;
        else vUv=axis.x>axis.z ? local.zy : local.xy;
    }
    if (aMaterial==1u && (aWindowId&0xffffff00u)==0x4A430000u) {
        vPineCover=float(aWindowId&255u)*(1./255.);
        color=mix(color,vec3(.98,.96,.93),vPineCover);
        vWindowId=0u;
    }
    if ((aWindowId>>24u)==0x57u && (aMaterial==10u || aMaterial==29u) && aColor.b>1.25) {
        bool left=aColor.g<1.;
        color=left ? vec3(-aColor.r,aColor.g*128.,1.) : vec3(aColor.rg,1.);
        vPineCover=-aColor.b;
    }
    vColor = uTintCarPaintOnly && aMaterial != 19u ? color : color * uTint;
    vMaterial = aMaterial;
    gl_Position = uViewProj * vec4(vWorldPos, 1.0);
}

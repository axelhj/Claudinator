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

void main() {
    vTerrainDelta = 0.;
    vTransitionId = 0u;
    vWindowId = aWindowId;
    uint aMaterial = aNormalMaterial >> 24;
    vec3 pos = aPos, normal = octNormal(aNormalMaterial), color = aColor;
    // Only the active building replaces its inward-facing blast lining
    // with furnished rooms, stairs, and real window openings.
    if (aMaterial == 2u && (aWindowId >> 24u) == 0x56u && uLobbyWindow.zw != vec2(0.)) {
        float id = float(aWindowId & 0xffffffu);
        if (uLobbyWindow.x == id || uLobbyWindow.x == -1. - id) {
            gl_Position = vec4(2.,0.,0.,1.);
            return;
        }
    }
    vUv = aUv;
    if (aMaterial==16u && aWindowId==kForestCrowns) {
        if ((uDebugOff & (kNoDistantForest|64u))!=0u) {
            gl_Position=vec4(2.,0.,0.,1.);
            return;
        }
        // One fixed plane, two triangles. Reverse the winding by swapping
        // top and bottom on the back side. The two roots never move in XZ.
        pos.y -= max(0.,aUv.y);
        bool front = dot(normal.xz,(uEye-uOffset-pos).xz)>=0.;
        vUv.y = front==(aUv.y>0.) ? 1. : 0.;
        pos.y += vUv.y*abs(aUv.y)*crownScale(pos+uOffset,color.x);
    }
    if (aMaterial == 0u) {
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
        if (uFadeMode == 6 || uFadeMode == 7) {
            bool scorch = uFadeMode == 7;
            // Bound the projected root even on slopes. Depth reconstruction in
            // the alpha pass makes the footprint follow the receiving surface.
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
            // Match the angular extent of the last light cascade, including
            // trees viewed off axis. Reuse a single quad for both shadows.
            float limit=uShadowFar[kCascades-1];
            float blend=scorch ? -1. : smoothstep(.85*limit,limit,dot(ray,uCameraForward));
            vec2 shift=scorch ? iTintScale.xy : -uFacing.xz/uFacing.y*(1.68*radius);
            vTransitionId=0x80000002u; // Reserved even ID for projected shadows.
            vUv=vec2(radius,blend);
            vPineCover=0.;
            vColor=vec3(shift,strength*uFadeRange.y);
            // Project the two cylinders separately. A sphere around their
            // union wastes most fragments at low viewing angles.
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
        // Match tree_batch::CrownRange for the leaf overlay, bark and both
        // sides of each tree transition. Only distance depends on this viewer.
        vec3 lodDelta = uEye - iPosYaw.xyz - uOffset;
        if (uTransitionSide < 0) {
            lodDelta += uTreeViewer.xyz;
            if (uTreeViewer.w > 0.) {
                // Additive layers use the scaled height, so flying into a
                // tall crown resolves its twigs even far above the trunk.
                lodDelta.y -= clamp(lodDelta.y,0.,uTreeViewer.w*iTintScale.w);
            } else lodDelta.y = uCrownFlight * max(abs(lodDelta.y),uNearTreeFade.y);
        }
        // Bark IDs use only the low byte. Pass the same per-tree blend to
        // every limb without allocating a new varying or another draw.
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
            // Reject whole opaque tree instances before rasterizing their leaf cards again.
            if (uTransitionSide < 0 && aMaterial != 18u) {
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
            vWindowId |= treeView(atan(axis.y,axis.x) - iPosYaw.w,aColor);
            color = vec3(1);
        } else axis = vec2(cos(iPosYaw.w), sin(iPosYaw.w));
        if (grassCard) vWindowId ^= (floatBitsToUint(iPosYaw.w) * 0x9E3779B1u) & 0x0FFFFF00u;
        mat2 turn = mat2(axis.x, -axis.y, axis.y, axis.x);
        float scale = iTintScale.w;
        if (uParkedCar) {
            // Signed 12-bit pitch and roll in the otherwise unused instance scale.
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
        // Preserve the planted yaw and every strand's XZ, including during fade.
        if (grassCard) {
            // The fine strips disappear in two stages. The entire draw
            // group drops their indices once even its nearest tuft has faded.
            vec2 band = aPos.z == 0. && uPlantVisibility.y > 0. ? uPlantVisibility : vec2(32.,49.);
            if ((aWindowId & 16u) != 0u) band = vec2(10.,17.);
            if ((aWindowId & 64u) != 0u) band = vec2(13.,25.);
            float dist = length(uEye-iPosYaw.xyz-uOffset);
            if (dist >= band.y) {
                gl_Position = vec4(2.,0.,0.,1.);
                return;
            }
            float fade = 1. - smoothstep(band.x,band.y,dist);
            pos.y *= scale * (1. - smoothstep(.08,.86,uWeather.x)) * fade;
            pos.y += grassRise(iTintScale.rb,turn*pos.xz);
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
        pos = bend(vec3(turn * pos.xz, pos.y).xzy * scale + iPosYaw.xyz, iPosYaw.xyz);
        normal = vec3(turn * normal.xz, normal.y).xzy;
        // An overhead atlas view has no geometric lighting normal. Carry its
        // rotated +U direction so the crown stays lit from the world sun.
        if (aMaterial==18u && (aWindowId&1u)!=0u) normal=vec3(axis.x,0.,axis.y);
                                                                                              
                                                                       
        if (aMaterial != 5u && aMaterial != 9u && aMaterial != 10u && aMaterial != 20u && aMaterial < 27u)
            color *= iTintScale.rgb;
        if (uAutumnCrown && (aMaterial==16u || aMaterial==18u)) {
            // Fixed roots give all view angles and LODs the same leaf stage.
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
    // See tintGroundCover. Terrain UVs carry fine slope plus the sampled
    // conifer density. Separate them here to preserve both across triangles.
    float pine = aMaterial == 0u ? floor(aUv.x * .5) : 0.;
    vUv.x -= pine * 2.;
    vPineCover = pine / 32.;
    // On asphalt this interpolator holds crossing wear instead of pine cover.
    if (aMaterial==1u && (aWindowId&0xffffff00u)==0x4A430000u) {
        vPineCover=float(aWindowId&255u)*(1./255.);
        color=mix(color,vec3(.98,.96,.93),vPineCover);
        vWindowId=0u;
    }
    // The white lobby tint stores the interval across a paired rear lane.
    // Decode its signed coordinate before interpolation (mews_glass.hpp).
    if ((aWindowId>>24u)==0x57u && (aMaterial==10u || aMaterial==29u) && aColor.b>1.25) {
        bool left=aColor.g<1.;
        color=left ? vec3(-aColor.r,aColor.g*128.,1.) : vec3(aColor.rg,1.);
        vPineCover=-aColor.b;
    }
    vColor = uTintCarPaintOnly && aMaterial != 19u ? color : color * uTint;
    vMaterial = aMaterial;
    gl_Position = uViewProj * vec4(vWorldPos, 1.0);
}

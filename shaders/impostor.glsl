                                                                                              
                                                                                               
                                                                                             
                                                         

const uint kImpostorMaterial = 18u;                                              

layout(binding = 6) uniform sampler2DArray uImpostorAlbedo;                           
layout(binding = 7) uniform sampler2DArray uImpostorNormal;                      

bool impostorKeep(uint layer, vec2 uv, out vec4 albedo) {
    albedo = texture(uImpostorAlbedo, vec3(uv, float(layer)));
    albedo.rgb /= max(albedo.a, 1e-3);
    float lod = textureQueryLod(uImpostorAlbedo, uv).x;
    return albedo.a >= max(0.5 - 0.05 * lod, 0.38);
}

                                                                                            
                                                                                             
                               
bool impostorFacing(uint layer, vec3 view, float threshold) {
    float overhead = smoothstep(0.50, 0.82, view.y);
    return (layer & 1u) == 0u ? overhead <= threshold : overhead > threshold;
}

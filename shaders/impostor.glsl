                                                                                              
                                                                                               
                                                                                             
                                                         

const uint kImpostorMaterial = 18u;                                              

layout(binding = 6) uniform sampler2DArray uImpostorAlbedo;                           
layout(binding = 7) uniform sampler2DArray uImpostorNormal;                      

float treeLayer(uint id) {
    return float(((id >> 1u) & 127u) * 9u + ((id & 1u) != 0u ? 8u : id >> 8u));
}

bool impostorKeep(uint layer, vec2 uv, out vec4 albedo) {
    albedo = texture(uImpostorAlbedo, vec3(uv, treeLayer(layer)));
    albedo.rgb /= max(albedo.a, 1e-3);
    float lod = textureQueryLod(uImpostorAlbedo, uv).x;
    // At long range the trunk can be considerably thinner than a texel.
    float stem = (layer & 1u) == 0u ? 1.0 - smoothstep(.34,.61,uv.y) : 0.0;
    float threshold = mix(.46,.29,smoothstep(0.,4.,lod));
    return abs(uv.x-.5) <= .5 && albedo.a >= mix(threshold,.035,stem*smoothstep(2.,5.,lod));
}

                                                                                            
                                                                                             
                               
float impostorOpacity(uint layer, vec3 view) {
    float overhead = smoothstep(0.50, 0.82, view.y);
    return (layer & 1u) == 0u ? 1.0 - overhead : overhead;
}

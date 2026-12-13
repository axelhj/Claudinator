                                                                                         
                                                                                           
                                                                                            
                                                                                               
               
uniform int uDither;

                                                                                    
float lodFadeNoise(vec2 pixel) {
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

bool lodFadeKeep(float weight) {
    if (uDither == 0) return true;
                                                                              
    bool first = uDither >= 3 ? weight >= 0.5 : lodFadeNoise(floor(gl_FragCoord.xy)) < weight;
    return (uDither == 1 || uDither == 3) ? first : !first;
}

                                                                      
                                                                        
                                                                      
layout(binding = 14) uniform usampler2DArray uFarTileCoverage;
uniform int uFarTileLevel = -1;
uniform ivec2 uFarTileOrigins[4];

bool farTileKeep(vec2 world, bool ground) {
    if (uFarTileLevel < 0) return true;
    ivec2 size = textureSize(uFarTileCoverage, 0).xy;
    float threshold = 255.0 * lodFadeNoise(floor(gl_FragCoord.xy));
    float metreSize = 2048.0;
    int fallback = -1;
    for (int level = 0; level < 4; ++level, metreSize *= 4.0) {
        ivec2 at = ivec2(floor(world / metreSize)) - uFarTileOrigins[level];
        if (all(greaterThanEqual(at, ivec2(0))) && all(lessThan(at, size))) {
            uint weight = texelFetch(uFarTileCoverage, ivec3(at, level), 0).r;
            if (weight == 0u) continue;
            fallback = level;
            if (ground || threshold < float(weight)) return level == uFarTileLevel;
        }
    }
    return fallback < 0 || fallback == uFarTileLevel;
}

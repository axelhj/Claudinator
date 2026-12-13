                                                                                
                                                            

uint mixBits(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

                                                                               
float hash(ivec2 cell, ivec2 period, int salt) {
    uvec2 c = uvec2((cell % period + period) % period);
    return float(mixBits(c.x + mixBits(c.y + mixBits(uint(salt))))) / 4294967296.0;
}

                                                                                          
float periodicNoise(vec2 q, ivec2 period, int salt) {
    ivec2 i = ivec2(floor(q));
    vec2 f = fract(q);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash(i, period, salt), b = hash(i + ivec2(1, 0), period, salt);
    float c = hash(i + ivec2(0, 1), period, salt), d = hash(i + ivec2(1, 1), period, salt);
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

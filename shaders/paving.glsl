// Sidewalks (Material::Paving) and kerbs (Material::Kerb), src/gen/road_parts.hpp. A sidewalk's
// uv is x = metres from the kerb, y = metres along it; a kerb wall's x = metres along. Along the
// kerb lies its granite top, then concrete slabs in rows: dark joints (faded out before they
// would shimmer), a tone and a slight tilt per slab, the odd newer or stained slab, gum spots,
// grass in some joints.
// Needs uAlbedo, windowRand (window.glsl), cotangentFrame.
const uint kPavingMaterial = 25u, kKerbMaterial = 26u;  // src/material_id.hpp
const float kKerbTop = 0.16, kSlab = 1.5;                // m

// 0..1: how much of a line of half width w at distance d covers the pixel (px metres wide).
float pavingLine(float d, float w, float px) {
    return 1.0 - smoothstep(w - px, w + px, d);
}

vec4 pavingSample(vec2 uv, vec2 offset, uint layer) {
    vec2 g1 = dFdx(uv) / kMaterialTile, g2 = dFdy(uv) / kMaterialTile;
    return textureGrad(uAlbedo, vec3((uv + offset) / kMaterialTile, float(layer)), g1, g2);
}

// Joints between kerb stones every metre (uv along x).
float kerbJoints(float along, float px) {
    float d = abs(fract(along + 0.5) - 0.5);
    return pavingLine(d, 0.004, px) * (1.0 - smoothstep(0.01, 0.04, px));
}

void paving(vec2 uv, vec3 geomN, vec3 worldPos, inout vec3 base, inout float roughness,
            inout float occlusion, inout vec3 n) {
    vec2 fw = fwidth(uv);
    float px = max(max(fw.x, fw.y), 1e-4);    // metres per pixel
    float fade = 1.0 - smoothstep(0.02, 0.1, px);  // joints and spots
    float x = abs(uv.x);
    if (x < kKerbTop) {  // the kerb's granite top, its joints and a rounded front edge
        base = pavingSample(uv.yx, vec2(0.0), kKerbMaterial).rgb;
        roughness = 0.75;
        float joint = kerbJoints(uv.y, px);
        base *= 1.0 - 0.6 * joint;
        base *= mix(1.15, 1.0, smoothstep(0.0, 0.025, x));  // the worn arris catches light
        float seam = pavingLine(kKerbTop - x, 0.006, px) * fade;  // against the first slab
        base *= 1.0 - 0.55 * seam;
        occlusion *= 1.0 - 0.4 * seam;
        return;
    }
    vec2 q = vec2(x - kKerbTop, uv.y);
    vec2 cell = floor(q / kSlab);
    uint id = windowHash(uint(int(cell.x) + 7) * 0x2c1b3c6du ^ uint(int(cell.y) + 100000) * 0x297a2d39u);
    float h0 = windowRand(id, 1u), h1 = windowRand(id, 2u), h2 = windowRand(id, 3u), h3 = windowRand(id, 4u);
    // Each slab its own patch of the texture, tone and tint.
    vec4 a = pavingSample(uv, vec2(h0, h1) * 37.0, kPavingMaterial);
    base = a.rgb * (0.84 + 0.26 * h2) * mix(vec3(1.0), vec3(1.03, 1.0, 0.95), h3);
    roughness = a.a;
    if (h0 > 0.95) base *= 1.12, roughness = 0.78;  // a newer slab
    else if (h0 < 0.06) base *= 0.82;              // stained
    // Joints, with a dirty fringe beside them; each direction faded by its own footprint (at a
    // glancing view the joints across the walk shrink far sooner than those along it).
    vec2 f = (q / kSlab - cell) * kSlab, d2 = min(f, kSlab - f), fw2 = max(fw, vec2(1e-4));
    vec2 fade2 = 1.0 - smoothstep(vec2(0.03), vec2(0.15), fw2);
    float joint = max(pavingLine(d2.x, 0.007, fw2.x) * fade2.x, pavingLine(d2.y, 0.007, fw2.y) * fade2.y);
    float d = min(d2.x, d2.y);
    float fringe = (1.0 - smoothstep(0.0, 0.06, d)) * max(fade2.x, fade2.y);
    base *= (1.0 - 0.6 * joint) * (1.0 - 0.1 * fringe);
    occlusion *= 1.0 - 0.45 * joint;
    // Grass in the joints round some slabs, in tufts along them.
    if (windowRand(id, 9u) < 0.3) {
        float tuft = smoothstep(0.45, 0.75, fract(sin(dot(floor(q * 6.0), vec2(12.9898, 78.233))) * 43758.5453));
        float grass = max(pavingLine(d2.x, 0.018, fw2.x) * fade2.x, pavingLine(d2.y, 0.018, fw2.y) * fade2.y) * tuft;
        base = mix(base, vec3(0.07, 0.1, 0.035), grass);
        roughness = mix(roughness, 0.95, grass);
    }
    // Settled slabs: a little tilt each.
    mat3 tbn = cotangentFrame(geomN, worldPos, uv);
    n = normalize(n + 0.035 * fade * (tbn[0] * (h1 - 0.5) + tbn[1] * (h2 - 0.5)));
    // Gum and spills: a few dark spots on a 0.4 m grid.
    vec2 sc = floor(q / 0.4);
    uint sid = windowHash(uint(int(sc.x) + 31) * 0x9E3779B9u ^ uint(int(sc.y) + 100000) * 0x85ebca6bu);
    if (windowRand(sid, 5u) < 0.05) {
        vec2 c = (sc + 0.2 + 0.6 * vec2(windowRand(sid, 6u), windowRand(sid, 7u))) * 0.4;
        float r = 0.008 + 0.012 * windowRand(sid, 8u);
        float spot = pavingLine(length(q - c), r, px) * fade;
        base = mix(base, base * 0.45, spot);
    }
}

                                                                                                
                                                                                                 
                                                                                             
                                                                                               
                        
                                                           
const uint kPavingMaterial = 25u, kKerbMaterial = 26u;                        
const float kKerbTop = 0.16, kSlab = 1.5;                    

                                                                                            
float pavingLine(float d, float w, float px) {
    return 1.0 - smoothstep(w - px, w + px, d);
}

// Keep aggregate colour, normals and occlusion on the same randomised
// patch. Explicit gradients avoid a blurry mip at slab and kerb boundaries.
vec4 pavingSample(vec2 uv, vec2 dx, vec2 dy, uint layer, mat3 frame, out vec3 n, out float occlusion) {
    vec3 tc = vec3(uv / kMaterialTile, float(layer));
    vec4 detail = textureGrad(uDetail, tc, dx, dy);
    vec2 tilt = detail.xy * 2. - 1.;
    n = normalize(frame * vec3(tilt, sqrt(max(1. - dot(tilt, tilt), 0.))));
    occlusion = detail.b;
    return textureGrad(uAlbedo, tc, dx, dy);
}

float kerbJoints(float along, float px) {
    float d = abs(fract(along + 0.5) - 0.5);
    return pavingLine(d, 0.004, px) * (1.0 - smoothstep(0.01, 0.04, px));
}

void squarePaving(vec2 uv,vec2 dx,vec2 dy,mat3 tbn,float px,
                  out vec3 base,out float roughness,out float occlusion,out vec3 n) {
    uint style=vWindowId&3u;
    vec2 pitch=style==2u ? vec2(.63,.39) : vec2(.88,.52);
    vec2 lattice=uv/pitch;
    lattice.x+=.5*mod(floor(lattice.y),2.);
    vec2 cell=floor(lattice);
    uint key=windowHash(uint(int(cell.x)+512)*0x4ab1da1du ^ uint(int(cell.y)+512)*0x2bd6286fu);
    vec2 offset=vec2(windowRand(key,0u),windowRand(key,1u));
    vec4 stone=pavingSample(uv+offset*17.,dx,dy,kPavingMaterial,tbn,n,occlusion);
    float detail=1.-smoothstep(.07,.38,px);
    vec3 ivory=style==1u ? vec3(1.13,1.02,.87) : vec3(1.13,1.05,.94);
    vec3 slate=style==0u ? vec3(.32,.33,.31) : vec3(.26,.34,.36);
    vec3 brick=style==2u ? vec3(.4,.49,.42) : vec3(.77,.43,.27);
    vec2 a=abs(uv);
    float r=length(a);
    float bands=min(abs(a.x-4.9),abs(a.y-4.9));
    float trim=pavingLine(abs(bands-.28),.042,px);
    float broad=pavingLine(bands,.157,px);
    float frame=mix(broad,1.,trim);
    vec3 colour=mix(ivory,mix(slate,brick,trim),frame);
    if (r<4.2) {
        float circle=pavingLine(abs(r-3.77),.18,px);
        float thread=pavingLine(abs(abs(r-3.77)-.29),.032,px);
        vec2 d=vec2(a.x+a.y,abs(a.x-a.y))*.707107;
        float cardinal=max(a.x,a.y)+min(a.x,a.y)*3.05;
        float diagonal=d.x+d.y*3.05;
        float ray=min(cardinal,diagonal*1.17);
        float compass=pavingLine(ray,3.37,px*2.);
        float edge=pavingLine(abs(ray-3.37),.14,px*2.);
        float hub=pavingLine(r,.54,px);
        vec3 facet=mix(slate,brick,.35+.65*smoothstep(-px,px,diagonal*1.17-cardinal));
        colour=mix(colour,facet,compass);
        colour=mix(colour,brick,max(circle,hub));
        colour=mix(colour,slate,max(max(edge,thread),pavingLine(abs(r-.6),.053,px)));
    }
    vec2 seam=(.5-abs(fract(lattice)-.5))*pitch;
    float joint=min(seam.x,seam.y);
    float mortar=pavingLine(joint,.006,px)*detail;
    float bevel=pavingLine(joint,.017,px)*detail;
    float wear=terrainNoise(uv*.74,px*.74);
    vec3 mineral=mix(vec3(.91,.88,.84),vec3(1.08,1.07,1.04),wear);
    float tone=1.+(.2*offset.x-.105)*detail;
    base=stone.rgb*colour*tone*mineral*(1.-.53*mortar-.12*bevel);
    occlusion*=1.-.35*mortar;
    roughness=clamp(.65+.16*wear+.08*(offset.y-.5)*detail+.12*mortar,.47,.95);
}

void paving(vec2 uv, vec3 geomN, vec3 worldPos, inout vec3 base, inout float roughness,
            inout float occlusion, inout vec3 n) {
    vec2 dx = dFdx(uv) / kMaterialTile, dy = dFdy(uv) / kMaterialTile;
    mat3 tbn = cotangentFrame(geomN, worldPos, uv);
    vec2 fw = fwidth(uv);
    float px = max(max(fw.x, fw.y), 1e-4);                       
    float fade = 1.0 - smoothstep(0.02, 0.1, px);                     
    if ((vWindowId>>16u)==0x5351u) {
        squarePaving(uv,dx,dy,tbn,px,base,roughness,occlusion,n);
        return;
    }
    float x = abs(uv.x);
    if (x < kKerbTop) {                                                                
        base = pavingSample(uv.yx, dx.yx, dy.yx, kKerbMaterial, mat3(tbn[1],tbn[0],tbn[2]), n, occlusion).rgb;
        roughness = 0.75;
        float joint = kerbJoints(uv.y, px);
        base *= 1.0 - 0.6 * joint;
        base *= mix(1.15, 1.0, smoothstep(0.0, 0.025, x));                                 
        float seam = pavingLine(kKerbTop - x, 0.006, px) * fade;                           
        base *= 1.0 - 0.55 * seam;
        occlusion *= 1.0 - 0.4 * seam;
        return;
    }
    vec2 q = vec2(x - kKerbTop, uv.y);
    vec2 cell = floor(q / kSlab);
    uint id = windowHash(uint(int(cell.x) + 7) * 0x2c1b3c6du ^ uint(int(cell.y) + 100000) * 0x297a2d39u);
    float h0 = windowRand(id, 1u), h1 = windowRand(id, 2u), h2 = windowRand(id, 3u), h3 = windowRand(id, 4u);
                                                             
    vec4 a = pavingSample(uv + vec2(h0, h1) * 37., dx, dy, kPavingMaterial, tbn, n, occlusion);
    base = a.rgb * (0.84 + 0.26 * h2) * mix(vec3(1.0), vec3(1.03, 1.0, 0.95), h3);
    roughness = a.a;
    if (h0 > 0.95) base *= 1.12, roughness = 0.78;                 
    else if (h0 < 0.06) base *= 0.82;                        
                                                                                               
                                                                                       
    vec2 f = (q / kSlab - cell) * kSlab, d2 = min(f, kSlab - f), fw2 = max(fw, vec2(1e-4));
    vec2 fade2 = 1.0 - smoothstep(vec2(0.03), vec2(0.15), fw2);
    float d = min(d2.x, d2.y);
    // Keep wear and moss continuous across the joint. Quantising a new
    // random value on each slab used to leave hard half-width green bars.
    float pore = .5, damp = 0.;
    if (d < .12 && fade > 0.) {
        pore = terrainNoise(q * 43., px * 43.);
        damp = terrainNoise(q * 2.8, px * 2.8);
    }
    float width = .005 + .005 * smoothstep(.43,.86,pore);
    float joint = max(pavingLine(d2.x, width, fw2.x) * fade2.x, pavingLine(d2.y, width, fw2.y) * fade2.y);
    float rim = (1. - smoothstep(.008,.085,d)) * fade;
    base *= (1. - .64 * joint) * (1. - (.063 + .19 * damp) * rim);
    occlusion *= 1. - .46 * joint;
    float spread = smoothstep(.51,.81,damp + .32 * (pore - .5));
    float moss = (1. - smoothstep(.003,.012 + .027 * spread + px,d)) * spread * fade;
    base = mix(base, vec3(.048,.078,.026) * (.7 + pore), .85 * moss);
    roughness = mix(roughness, .95, moss);

    vec2 slope = sign(f - .5 * kSlab) * smoothstep(vec2(.002),vec2(.007),d2) *
                 (1. - smoothstep(vec2(.009),vec2(.027),d2));
    slope.x *= sign(uv.x);
    slope = .30 * slope + .035 * (vec2(h1,h2) - .5);
    n = normalize(n + fade * (tbn[0] * slope.x + tbn[1] * slope.y));

    vec2 sc = floor(q / 0.4);
    uint sid = windowHash(uint(int(sc.x) + 31) * 0x9E3779B9u ^ uint(int(sc.y) + 100000) * 0x85ebca6bu);
    if (windowRand(sid, 5u) < 0.05) {
        vec2 c = (sc + 0.2 + 0.6 * vec2(windowRand(sid, 6u), windowRand(sid, 7u))) * 0.4;
        float r = 0.008 + 0.012 * windowRand(sid, 8u);
        float spot = pavingLine(length(q - c), r, px) * fade;
        base = mix(base, base * 0.45, spot);
    }
}

// Stagger each course independently. The same stone key drives relief,
// mineral colour and mortar wear on the quay and the inner hall walls.
void masonry(vec2 uv,vec3 normal,inout vec3 base,inout float roughness,inout float ao,inout vec3 n) {
    vec2 px=max(fwidth(uv),vec2(.0001));
    float row=floor(uv.y/.43);
    uint seed=windowHash(uint(int(row)+1536));
    vec2 span=vec2(.72+.62*windowRand(seed,0u),.43);
    vec2 grid=uv/span+vec2(windowRand(seed,1u),0.);
    uint key=windowHash(seed^uint(int(floor(grid.x))+1536)*0x4ab1da1du);
    vec2 f=fract(grid)-.5;
    vec2 dist=(.5-abs(f))*span;
    float edge=min(dist.x,dist.y);
    float width=dist.x<dist.y ? px.x : px.y;
    float detail=1.-smoothstep(.055,.48,width);
    float joint=(1.-smoothstep(.003-width,.014+width,edge))*detail;
    float bevel=(1.-smoothstep(.009-width,.041+width,edge))*detail;
    float tone=mix(.76,1.18,windowRand(key,0u));
    vec3 stone=mix(vec3(.79,.88,.93),vec3(1.10,1.04,.91),windowRand(key,2u));
    base*=mix(vec3(1.),tone*stone,detail)*(1.-.52*joint-.13*bevel);
    ao*=1.-.42*joint;
    roughness=.89;
    vec2 outward=sign(f)*vec2(dist.x<dist.y,dist.x>=dist.y);
    n=normalize(n+cotangentFrame(normal,vWorldPos,uv)*vec3(outward*.36*(bevel-joint),0.));
}

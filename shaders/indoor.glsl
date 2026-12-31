

vec3 counterLighting(vec3 q,vec2 side,vec3 n,vec3 ray,vec3 base,float rough,float metal) {
    if (q.y<-.035 || abs(q.x)>3.87 || q.z< -1.96 || q.z>4.91) return vec3(0.);
    const vec3 warm=vec3(1.,.79,.52);
    if (q.z<0.) {
        if (abs(q.x)>3.36 || q.y> -uShowroom.w+.19) return vec3(0.);
        float stepY=-uShowroom.w*clamp((1.58-q.x)/4.69,0.,1.);
        float dy=stepY+.23-q.y, dz=q.z+1.79;
        float wash=1./(1.+3.*dy*dy+2.1*dz*dz);
        vec3 lamp=vMaterial==kLampMaterial ? vColor*1.83*(1.-uDaylight.z) : vec3(0.);
        return lamp+warm*base*(.08+.52*wash);
    }
    if (q.y>2.57) return vec3(0.);
    if (vMaterial==kLampMaterial) return vColor*1.96*(1.-uDaylight.z);
    vec3 localN=vec3(dot(n.xz,side),n.y,dot(n.xz,uShopFront));
    vec3 strip=vec3(clamp(round(q.x/2.37),-1.,1.)*2.37,2.374,1.72)-q;
    vec3 shelf=vec3(0.,2.28-q.y,4.19-q.z);
    float diffuse=max(0.,dot(localN,normalize(strip)))/(1.+.22*dot(strip,strip));
    float rack=smoothstep(2.7,4.3,q.z)*smoothstep(.72,1.05,q.y);
    float edge=max(0.,dot(localN,normalize(shelf)))/(1.+.52*dot(shelf,shelf));
    vec3 light=vec3(1.,.92,.8)*(.15+.65*diffuse)+warm*rack*(.36+.88*edge);
    float shine=0.;
    if (ray.y>.025 && q.y<2.37) {
        vec2 r=vec2(dot(ray.xz,side),dot(ray.xz,uShopFront))/ray.y;
        vec2 p=q.xz+r*(2.37-q.y);
        float blur=.05+.62*rough*rough;
        float offset=abs(p.x-clamp(round(p.x/2.37),-1.,1.)*2.37);
        shine=(1.-smoothstep(.63,.74+blur,offset))*(1.-smoothstep(.082,.13+blur,abs(p.y-1.72)));
        p=q.xz+r*max(0.,2.28-q.y);
        shine+=rack*(1.-smoothstep(.04,.07+blur,abs(p.y-4.19)));
    }
    return base*light*(1.-.38*metal)+warm*shine*mix(.19,.89,metal)*pow(1.-rough,2.);
}

vec3 displayLighting(vec3 position, vec3 n, vec3 ray, vec3 base, float rough, float metal, bool paint) {
    vec3 d=position-uShowroom.xyz;
    vec2 side=vec2(uShopFront.y,-uShopFront.x);
    vec3 q=vec3(dot(d.xz,side),d.y,dot(d.xz,uShopFront));
    if (uShowroom.w<0.) return counterLighting(q,side,n,ray,base,rough,metal);
    if (abs(q.x)>9.31 || q.z< -11.88 || q.z>.1 || q.y< -.035 || q.y>4.24) return vec3(0.);
    if (vMaterial==kLampMaterial && q.y>3.98) return vColor*2.35*uShowroom.w;
    float toLamps=4.05-q.y;
    float offset=4.05*round(q.x/4.05)-q.x;
    vec3 toStrip=vec3(offset*side.x,max(.08,toLamps),offset*side.y);
    float diffuse=.28+.64*max(0.,dot(n,normalize(toStrip)));
    float edge=1.-.56*smoothstep(-1.75,.1,q.z);
    vec3 light=diffuse*base*(1.-.6*metal);
    if (ray.y>.015 && toLamps>0.) {
        vec2 at=d.xz+ray.xz*(toLamps/ray.y);
        float x=dot(at,side);
        float distanceToLamp=abs(x-4.05*clamp(round(x/4.05),-2.,2.));
        float blur=paint ? .07 : .06+rough*rough*.64;
        float strip=(1.-smoothstep(.085,.12+blur,distanceToLamp))*
            (1.-smoothstep(5.35,5.48+blur,abs(dot(at,uShopFront)+5.9)));
        light+=strip*(paint ? .76 : mix(.28,1.18,metal)*pow(1.-rough,2.));
    }
    return light*vec3(1.,.98,.93)*uShowroom.w*edge;
}

vec3 lobbyStone(vec2 at, vec3 ray, vec3 base) {
    vec3 r = transpose(mat3(uModel)) * ray;
    float grazing = 1. - clamp(r.y, 0., 1.);
    vec2 ceiling = at + r.xz * (uLobbyCeiling.w / max(.05, r.y));
    vec2 grid = (ceiling - uLobbyCeiling.xy) / vec2(uLobbyCeiling.z, 1.48);
    vec2 d = abs(fract(grid) - vec2(.5, .31));
    float track = (1.-smoothstep(.025,.088,d.x))*smoothstep(.16,.56,r.y);
    float glow = exp(-dot(d, d) * 55.) * smoothstep(.16, .6, r.y);
    vec3 reflected = vec3(.87, .84, .8) * (1.-.39*track) + vec3(.92,.8,.58)*glow;

    // Project the same ray onto the first glass wall before the ceiling.
    // The local bounds also work for towers rotated off the street grid.
    vec2 span=2.*uLobbyBounds.zw-.62;
    vec2 local=at-uLobbyCeiling.xy;
    vec2 exits=mix(local,span-local,greaterThan(r.xz,vec2(0)))/max(abs(r.xz),vec2(.0001));
    float tWall=max(0.,min(exits.x,exits.y));
    vec2 hit=local+r.xz*tWall;
    float along=exits.x<exits.y ? hit.y : hit.x;
    float frame=abs(fract(along/2.1+.5)-.5);
    float blur=min(.28,.047+.009*tWall);
    float pane=smoothstep(.01,.04+blur,frame)*smoothstep(.1,.85,tWall*r.y);
    float window=1.-smoothstep(-.4,.4,tWall*r.y-uLobbyCeiling.w);
    vec3 glass=vec3(.31,.33,.34)+vec3(.89,.97,1.04)*pane*(1.-.86*uDaylight.y);
    reflected=mix(reflected,glass,window);
    float occlusion = 0.;
    for (int i = 0; i < 2; ++i) {
        vec4 face = i == 0 ? uLobbyLift : uLobbyDesk;
        if (face.z == 0.) continue;
        vec2 delta = at - face.xy;
        float along = min(abs(delta.x), abs(delta.x - face.w * 2.93));
        if (i == 1) along = abs(delta.x);
        float distanceToBase = length(vec2(max(0., along - face.z), delta.y));
        occlusion += .34 * exp(-distanceToBase * 3.2);
        if (delta.y < 0. || r.z >= -.001) continue;
        float t = -delta.y / r.z;
        float x = delta.x + r.x * t, y = r.y * t;
        float blur = .045 + .075 * t;
        float extent = abs(x) - face.z;
        if (i == 0 && face.w != 0.) extent = min(extent, abs(x - face.w * 2.93) - 1.7);
        float mask = (1. - smoothstep(-blur, blur, extent)) * (1. - smoothstep(tWall, tWall + blur, t));
        mask *= 1. - smoothstep(-blur, blur, y - (i == 0 ? uLobbyCeiling.w : face.w));
        vec3 panel = vec3(.56, .51, .45);
        if (i == 0 && y < 2.45) {
            panel *= 1. - .52 * (1. - smoothstep(.71 - blur, .71 + blur, abs(x)));
            panel += vec3(.7, .61, .47) * exp(-abs(abs(x) - .78) / blur);
        }
        reflected = mix(reflected, panel, mask);
    }
    return mix(base, reflected, .23 + .41 * grazing) * (1. - occlusion);
}

                                                                                       
#include "room_light.glsl"

vec3 indoorLook(uint material, vec3 tint, vec3 normal, vec3 position, vec2 uv) {
    if (material == 28u) return tint * 2.5;
    if (material == 5u && tint.r>1.65 && tint.g>1.5) return tint*1.95;


    if (material == 9u || material == 25u) {
        vec3 eye = normalize(uCameraPos - position);
        vec3 ray = reflect(-eye, normal);
        float edge = pow(1.0 - clamp(dot(eye, normal), 0.0, 1.0), 4.0);
        float angle = atan(ray.x, ray.z + 1.e-6);
        float bays = pow(.5 + .5 * cos(angle * 10.0), 6.0);
        float ribbon = exp(-abs(ray.y - .43) * 24.);
        float soft = .5 + .5 * cos(angle * 5.0 + .6);
        if (material == 9u) {
            float grain = texture(uAlbedo, vec3(uv * vec2(.19, 4.2), 9.)).r;
            float sky = .24 + .62 * soft + .86 * bays + .32 * edge;
            sky += .32 * pow(.5 + .5 * cos(angle * 34. + .8), 8.);
            return tint * (sky * (.93 + .14 * grain) + .13 * normal.y) +
                   vec3(1., .87, .68) * (.44 * ribbon + .18 * pow(soft, 20.));
        }
        vec2 st = uv / vec2(1.7, .85);
        vec2 border = min(fract(st), 1. - fract(st));
        vec2 joint = smoothstep(vec2(0.), .004 + fwidth(st), border);
        vec3 grain = texture(uAlbedo, vec3(uv * .31, float(kConcreteLayer))).rgb;
        float diffuse = .78 + .09 * normal.y + .1 * max(0., dot(normal, normalize(vec3(.4,.6,.7))));
        float glossy = (.045 + .21 * edge) * (soft + .52 * bays + .58 * ribbon);
        vec3 stone = tint * (diffuse + .32 * (grain - .5)) + glossy;
        if (normal.y > .99 && uLobbyCeiling.w > 5.25)
            stone = lobbyStone(vec2(uv.x, -uv.y), ray, stone);
        else stone += vec3(.24, .17, .08) * exp(-abs(uv.y - uLobbyCeiling.w + .44) * 1.7);
        return stone * (.84 + .16 * joint.x * joint.y);
    }
    const uint kFloorBoards = 31u, kFloorTile = 32u;
    if (material != kConcreteLayer && material != kFloorBoards && material != kFloorTile) {
        vec3 light = normalize(vec3(0.52, 0.91, -0.37));
        float diffuse = 0.49 + 0.32 * max(0.0, dot(light, normal)) + 0.09 * normal.y;
        vec4 finish = texture(uAlbedo, vec3(uv / kMaterialTile, float(material)));
        float grain = dot(finish.rgb, vec3(.33));
        float weight = material == 22u ? .36 : .14;
        vec3 reflected = vec3(.06,.046,.03) * max(0.,-normal.y);
        vec3 surface=tint*(diffuse*mix(1.,.6+grain,weight)+reflected);
        return roomLight(surface,normal,position,0.);
    }

    vec3 tile = vec3(uv / kMaterialTile, float(material));
    vec4 colour = texture(uAlbedo, tile), detail = texture(uDetail, tile);
    vec3 n = normalize(cotangentFrame(normal, position, uv) * tangentNormal(detail));
    const vec3 lamp = vec3(0.42, 0.85, 0.32);
    float diffuse = 0.52 * detail.b + 0.35 * max(dot(n, lamp), 0.0);
    vec3 view = normalize(uCameraPos - position);
    float highlight = pow(max(dot(n, normalize(lamp + view)), 0.0), mix(55.0, 8.0, colour.a));
    vec3 surface=tint*colour.rgb*diffuse + vec3(.045*(1.-colour.a)*highlight);
    float gloss=material==kFloorBoards ? .22 : material==kFloorTile ? .35 : 0.;
    return roomLight(surface,n,position,gloss*(1.-colour.a));
}

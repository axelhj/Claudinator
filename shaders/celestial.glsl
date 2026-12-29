// Directions only, independent of world coordinates and camera origin.
vec3 skyHash(vec3 p) {
    p=fract(p*vec3(.1031,.1030,.0973));
    p+=dot(p,p.yxz+33.33);
    return fract((p.xxy+p.yxx)*p.zyx);
}

float dust(vec2 uv) {
    vec2 p=floor(uv), f=fract(uv);
    f=f*f*(3.-2.*f);
    vec3 n=skyHash(vec3(p,8.)), m=skyHash(vec3(p+vec2(0,1),8.));
    float b=skyHash(vec3(p+vec2(1,0),8.)).x, d=skyHash(vec3(p+1.,8.)).x;
    return mix(mix(n.x,b,f.x),mix(m.x,d,f.x),f.y);
}

// One candidate per tile on six cube faces. The high-frequency layer
// becomes a soft background when more than one star fits in a pixel.
vec3 stars(vec2 plane,float face,float scale,float pixel,float visibility,float energy) {
    vec2 uv=plane*scale;
    vec3 h=skyHash(vec3(floor(uv),face+scale));
    if (h.z>=visibility) return vec3(0);
    float magnitude=h.z/visibility;
    vec2 dp=fract(uv)-(.16+.68*h.xy);
    float spread=pixel*scale;
    float brightness=pow(1.-magnitude,5.);
    float radius=clamp(spread*(.56+.55*brightness),.003,.24);
    float core=exp(-dot(dp,dp)/(radius*radius));
    vec3 tint=mix(vec3(.58,.78,1.),vec3(1.,.79,.54),h.y);
    float flux=energy*(.085+brightness*1.73)*core;
    return tint*mix(flux,energy*.012,smoothstep(.35,1.35,spread));
}

vec3 starField(vec3 dir,float pixel) {
    const vec3 noon=normalize(vec3(.45,.8,.3));
    const vec3 west=normalize(vec3(.3,0.,-.45));
    float s=sin(uHourAngle), c=cos(uHourAngle);
    vec3 p=vec3(dot(dir,c*noon+s*west),dot(dir,c*west-s*noon),dot(dir,cross(noon,west)));
    vec3 a=abs(p);
    float face;
    vec2 st;
    if (a.x>=max(a.y,a.z)) { face=sign(p.x); st=p.yz/a.x; }
    else if (a.y>a.z) { face=2.*sign(p.y); st=p.zx/a.y; }
    else { face=3.*sign(p.z); st=p.xy/a.z; }
    vec2 uv=.5+.5*st;
    float dx=.5*pixel*(1.+.67*dot(st,st));
    float rural=1.-uSkyGlow;
    vec3 points=stars(uv,face,33.,dx,.36,2.1)*mix(.42,1.,rural);
    points+=stars(uv,face,139.,dx,.34,.23)*(.06+.94*rural);
    // Inclined Milky Way with a broken dark lane and a granular outer halo.
    vec3 pole=normalize(vec3(.28,.92,.35));
    vec2 cloud=vec2(dot(p,normalize(cross(pole,vec3(0,0,1)))),dot(p,pole));
    vec2 place=cloud*vec2(7.,13.)+p.z*vec2(4.,.25);
    float swirls=dust(place)*.53+dust(place*2.7)*.30+dust(place*7.)*.17;
    float lat=cloud.y+.14*(swirls-.5);
    float band=exp(-lat*lat*19.)*(.25+.75*swirls);
    float lane=1.-.78*exp(-pow(abs(lat+.047),2.)*1650.);
    float milky=band*lane*pow(max(swirls,.01),1.6);
    vec3 haze=mix(vec3(.30,.48,1.),vec3(1.,.71,.56),swirls);
    vec3 fine=stars(uv,face,624.,dx,.30+.63*band,.054);
    return points+rural*rural*(milky*haze*.133+fine*(.4+3.6*band));
}

vec3 lunarDisc(vec3 ray,float pixel) {
    vec3 centre=uMoonDisk.xyz;
    float distance=length(ray-centre);
    vec3 light=vec3(.79,.87,1.);
    vec3 halo=.086*light*exp(-distance*12.)+.19*light*exp(-distance*48.);
    const float radius=.016;
    if (distance>radius+pixel) return halo;
    vec3 right=normalize(cross(centre,vec3(0,1,0)));
    vec2 uv=vec2(dot(ray,right),dot(ray,cross(right,centre)))/radius;
    float z=sqrt(max(0.,1.-dot(uv,uv)));
    float maria=dust(uv*3.2+vec2(6.7,3.8))*.72+dust(uv*8.)*.28;
    float textureShade=.48+.65*smoothstep(.27,.76,maria);
    float lit=smoothstep(-.05,.14,z-.64*uv.x);
    float cover=1.-smoothstep(radius-pixel*.67,radius+pixel*.67,distance);
    return halo+cover*textureShade*light*(.045+lit*(1.15+.95*z));
}

vec3 heavens(vec3 dir,vec3 base) {
    float pixel=max(length(dFdx(dir)),length(dFdy(dir)));
    float clear=1.-smoothstep(.20,.82,uWeather.z);
    float horizon=smoothstep(-.012,.045,dir.y);
    float night=uDaylight.y;
    float sunHeight=uSunDisk.y;
    float d=length(dir-uSunDisk.xyz);
    float warm=1.-smoothstep(.02,.36,abs(sunHeight));
    vec3 amber=mix(vec3(1.,.34,.075),vec3(1.,.93,.74),smoothstep(.0,.30,sunHeight));
    vec3 sky=base;
    float twilight=warm*clear*(1.-smoothstep(.68,1.,night));
    sky+=twilight*vec3(1.,.25,.04)*exp(-abs(dir.y)*5.-d*1.55)*1.6;
    if (sunHeight>-.025) {
        float disk=1.-smoothstep(.009-pixel*.7,.009+pixel*.7,d);
        vec3 glow=amber*(disk*62.+6.2*exp(-d*97.)+.91*exp(-d*15.)+.17*exp(-d*5.));
        sky+=clear*smoothstep(-.014,.016,sunHeight)*horizon*glow;
    }
    if (night>.01) {
        float dark=smoothstep(.32,1.,night);
        float skyMask=smoothstep(-.005,.34,dir.y);
        float urban=uSkyGlow*exp(-max(0.,dir.y)*3.2);
        sky=mix(sky,vec3(.0019,.0038,.010)+vec3(.066,.038,.019)*urban,.86*skyMask*dark*clear);
        float moon=1.-smoothstep(.015,.017,length(dir-uMoonDisk.xyz));
        sky+=dark*clear*horizon*(lunarDisc(dir,pixel)+
             (1.-moon)*smoothstep(.005,.235,dir.y)*starField(dir,pixel));
    }
    return sky;
}

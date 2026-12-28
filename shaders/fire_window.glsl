// Interior fire stays visible in daylight. Break up both the upper soot
// layer and the light at the sill, with independent phases across the street.
float fireLight(vec2 uv,vec3 p,float time) {
    float x=dot(p.xz,vec2(2.44,3.98));
    float t=time*6.8+1.6*x;
    float front=.49+.18*sin(t)+.14*sin(2.24*t+x)+.12*sin(2.8*x-time*4.);
    float flame=1.-smoothstep(front-.3,front+.32,uv.y);
    return .28+flame*(3.25+.61*sin(t*1.53+uv.x*9.));
}

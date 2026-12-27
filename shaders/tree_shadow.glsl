// Both atlas LODs have the same silhouette and lighting. Estimate a rounded
// crown's exposed rim, dark interior and backlit side before atmospheric fog.
float crownLight(uint id,vec2 uv,vec3 axis,vec3 view) {
    vec2 q=2.*uv-1.;
    if ((id&1u)!=0u) {
        vec2 radial=axis.xz*q.x+vec2(axis.z,-axis.x)*q.y;
        float core=1.-smoothstep(.04,.90,dot(radial,radial));
        return clamp(.89-.21*core+.33*dot(radial,kSunDir.xz),.49,1.06);
    }
    float flank=dot(cross(vec3(0,1,0),axis),kSunDir);
    float back=dot(view.xz,kSunDir.xz);
    float lower=1.-smoothstep(.27,.98,uv.y);
    float core=1.-smoothstep(.0,.82,abs(q.x));
    return clamp(.91-.24*lower-.115*core+.31*flank*q.x+.19*back,.38,1.08);
}

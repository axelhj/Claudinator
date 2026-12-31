// Match the regular ceiling panels in gen::interiorShell. The falloff
// reaches zero between rows so switching to the next panel is smooth.
vec2 panelOffset(vec2 point, vec2 span, vec2 count) {
    vec2 spacing = span / count;
    vec2 coordinate = point/spacing + .5*count;
    vec2 panel = clamp(floor(coordinate),vec2(0),count-1.)+.5;
    return (panel-coordinate)*spacing;
}

struct CeilingGrid {
    vec2 side, front, span, count, local, offset;
    float edge, pool;
};

CeilingGrid roomGrid(vec3 position) {
    vec2 f=uLobbyWindow.zw, side=vec2(f.y,-f.x);
    vec2 delta=position.xz-uLobbyBounds.xy;
    vec2 local=vec2(dot(delta,side),dot(delta,f));
    vec2 span=2.*uLobbyBounds.zw-.10;
    vec2 count=clamp(ceil(span/7.),1.,8.);
    vec2 border=.5*span-abs(local);
    vec2 off=panelOffset(local,span,count);
    vec2 spread=abs(off)*count/span;
    float pool=1.-smoothstep(.06,.50,max(spread.x,spread.y));
    return CeilingGrid(side,f,span,count,local,off,min(border.x,border.y),pool);
}

vec3 toPanel(CeilingGrid grid, float gap) {
    vec2 d=grid.offset.x*grid.side+grid.offset.y*grid.front;
    return normalize(vec3(d.x,gap,d.y));
}

// Animated people use a separate PBR draw. Carry the soft panel fill
// through the same bounds, fading it out through open doorways.
vec3 occupantLight(vec3 at, vec3 base, vec3 n, float facing) {
    CeilingGrid grid=roomGrid(at);
    float indoors=smoothstep(-.10,.77,grid.edge);
    vec3 lamp=toPanel(grid,1.9);
    float diffuse=.20+.105*n.y+.20*uDaylight.z+grid.pool*(.16+.39*max(0.,dot(n,lamp)));
    float rim=(.58+.42*n.y)*pow(1.-clamp(facing,0.,1.),3.);
    return vec3(1.,.84,.70)*(indoors*(base*diffuse+.041*rim));
}

vec3 roomLight(vec3 surface, vec3 normal, vec3 position, float gloss) {
    if (uLobbyCeiling.w<=1. || min(uLobbyBounds.z,uLobbyBounds.w)<=1.) return surface;
    CeilingGrid grid=roomGrid(position);
    float edge=grid.edge;
    float y=position.y-uOffset.y;
    if (y<-.12 || edge<-.20) return surface;
    // Tall reception areas have separate light strips and reflections.
    if (uLobbyCeiling.w>5.25 && y<uLobbyCeiling.w+.06) return surface;
    // Only the ground floor has its exact ceiling height in the draw.
    // Approximate upper rooms from surface orientation, to avoid snapping
    // the light across an assumed storey boundary on the staircase.
    float room=min(3.35,uLobbyCeiling.w);
    float guess=room*(.49+.44*normal.y);
    float gap=max(.03,mix(uLobbyCeiling.w-y,guess,smoothstep(uLobbyCeiling.w-.21,uLobbyCeiling.w+.10,y)));
    float pool=grid.pool;
    float reach=1./(1.+.38*dot(grid.offset,grid.offset)+.069*gap*gap);
    vec3 light=toPanel(grid,max(.20,gap));
    float direct=pool*reach*(.48+.85*max(0.,dot(normal,light)));
    float sky=(1.-uDaylight.z)*(.23+.09*max(0.,normal.y))/(1.+.28*edge*edge);
    float skirting=(1.-smoothstep(.015,.38,y))*(1.-abs(normal.y));
    float seam=(1.-smoothstep(.24,.74,edge))*abs(normal.y);
    float ao=1.-.25*skirting-.24*seam;
    const vec3 warm=vec3(1.,.79,.57), cool=vec3(.69,.86,1.);
    vec3 lit=surface*(vec3(.74,.735,.74)+.90*direct*warm+sky*cool)*ao;
    if (normal.y<-.85) lit+=warm*(.36*pool*reach);
    if (gloss>0. && normal.y>.90) {
        // Intersect the reflected ray with the panel grid. Ground and
        // upper floors use the same local spacing with no cubemap reads.
        vec3 ray=reflect(normalize(position-uCameraPos),normal);
        float rise=gap/max(.12,ray.y);
        vec2 end=grid.local+vec2(dot(ray.xz,grid.side),dot(ray.xz,grid.front))*rise;
        vec2 reflected=abs(panelOffset(end,grid.span,grid.count));
        float blur=.20+.115*rise;
        float panel=length(max(vec2(0),reflected-vec2(.32,.62)));
        float glint=1.-smoothstep(.0,blur,panel);
        lit+=warm*(glint*gloss/(1.+.025*rise*rise))*smoothstep(.035,.22,ray.y);
    }
    return lit;
}

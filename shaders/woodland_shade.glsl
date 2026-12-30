// The last shadow cascade is camera-depth based. A circular footprint
// fills the gap under the crown as the mapped shadow recedes. Distance
// from the viewer bounds the outer edge even at the sides of the image.
const float kWoodlandRadius=1.62f;
float woodlandShade(float limit,float depth,float range,float radius,float height) {
    float handoff=smoothstep(.85f*limit,limit,depth);
    float outer=1.f-smoothstep(1.63f*limit,2.f*limit,range);
    float falloff=1.f-smoothstep(.14f,kWoodlandRadius,radius);
    // Allow sloping ground. Avoid darkening the lower leaves of the tree.
    float slab=.15f+.56f*radius;
    float ground=1.f-smoothstep(.44f*slab,slab,height);
    return .57f*handoff*outer*falloff*ground;
}

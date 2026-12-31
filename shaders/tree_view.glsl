const float treeStep = 6.28318530718 / 16.0;
uint treeView(float yaw, vec3 anchor) {
    float turn = yaw/treeStep;
    int index = int(floor(turn));
    uint view = uint(index & 15)<<8u;
    float fraction=fract(turn);
    if (fraction<.045 || fraction>.955) return uint(int(round(turn))&15)<<8u;
    view |= uint(round((fraction-.045)*(255./.91)))<<12u;
    if (anchor.z < .999) {
        float a = (float(index)+.5)*treeStep;
        float delta = -2.*sin(.5*treeStep)*dot(anchor.xy-.5,vec2(sin(a),cos(a)));
        view |= (uint(int(round(clamp(delta*320.,-63.,63.)))) & 127u)<<20u;
        view |= uint(round(anchor.z*31.))<<27u;
    }
    return view;
}

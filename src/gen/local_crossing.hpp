#pragma once

// The flat approach extends several survey intervals for the wheels of
// the train. Only the road itself needs a concrete and rubber apron.
void localCrossing(const Ctx& c,const town::LocalLine& line,std::size_t i,std::size_t j) {
    if (c.collide) return;
    const auto a=c.rail.pts[i],b=c.rail.pts[j];
    const double length=glm::distance(a,b);
    if (length<.01) return;
    const auto axis=(b-a)/length;
    const town::LevelCrossing* road=nullptr;
    auto distance=length*2.;
    for (const auto& x:line.signs) {
        const auto d=glm::distance(x.centre,(a+b)*.5);
        if (d<distance) road=&x,distance=d;
    }
    const double middle=road ? glm::dot(road->centre-a,axis) : -1.;
    const double skew=road ? std::abs(glm::dot(road->along,axis)) : 0.;
    const double half=road ? (road->halfWidth+.55+2.*skew)/std::sqrt(std::max(.4,1.-skew*skew)) : 0.;
    const auto at=[&](double x,double s,double y) {
        return glm::mix(c.at(i,x,y),c.at(j,x,y),float(s/length));
    };
    const auto band=[&](double start,double end,double left,double right,double y) {
        const auto lo=std::max(0.,start),hi=std::min(length,end);
        if (hi-lo<.005) return;
        face(c.m,at(left,lo,y),at(left,hi,y),at(right,hi,y),at(right,lo,y),{0,1,0});
    };
    if (middle+half>0. && middle-half<length) {
        // Keep the rubber between the rails clear of the wheel flanges.
        const int count=std::max(1,int(std::ceil(half*2./1.76)));
        for (int k=0;k<count;++k) {
            const double lo=middle+half*(2.*k/count-1.)+.017;
            const double hi=lo+2.*half/count-.034;
            c.m.surface={Material::Rubber,{.205f,.201f,.195f}};
            band(lo,hi,-.633,.633,.133);
            c.m.surface={Material::Concrete,{.58f,.571f,.55f}};
            for (double side:{-1.,1.}) band(lo,hi,side*.796,side*2.22,.132);
        }
    }
    if (c.lod) return;
    c.m.surface={Material::TrimPaint,{.32f,.25f,.19f}};
    const int ties=std::max(1,int(length/.65));
    for (int k=0;k<ties;++k) {
        const double s=length*(k+.5)/ties;
        if (std::abs(s-middle)>half+.15) band(s-.101,s+.101,-1.24,1.24,.13);
    }
}

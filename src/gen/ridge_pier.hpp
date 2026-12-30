#pragma once

// Included inside viaduct.cpp. A tall valley pier carries the two girders
// on separate bearings. Taper the concrete box down to a load-spreading
// plinth. On a slope its outer faces continue into the rock at each corner.
template<class Builder>
void ridgePier(Builder& b,const Station& q) {
    const auto along=q.along(),side=glm::normalize(q.n);
    const double soffit=b.top(q,0.)-kDeckDepth,foot=b.ground(q.c),height=soffit-foot;
    if (height<.06) return;
    const double head=b.halfWidth-.24;
    if (height<5.) {
        b.m.surface=kSoffit;
        b.box(q.c,along,side,1.08,head*.72,foot-1.6,soffit-.21,true);
        b.m.surface=kWall;
        b.box(q.c,along,side,1.16,head,soffit-.36,soffit+.05,true);
        return;
    }

    struct Ring {
        double y,depth,width;
        glm::dvec2 corner(int i,int count) const {
            if (count==4) return {i==0 || i==3 ? -depth : depth,i<2 ? -width : width};
            const double cut=std::min(.34,.21*std::min(depth,width));
            const glm::dvec2 octagon[]{
                {-depth+cut,-width},{depth-cut,-width},{depth,-width+cut},{depth,width-cut},
                {depth-cut,width},{-depth+cut,width},{-depth,width-cut},{-depth,-width+cut}};
            return octagon[i];
        }
    };
    const int count=b.lod==2 ? 4 : 8;
    const auto xy=[&](const Ring& ring,int i) {
        const auto corner=ring.corner(i,count);
        return q.c+along*corner.x+side*corner.y;
    };
    const auto course=[&](Ring bottom,Ring top,bool bed=false) {
        const auto base=[&](glm::dvec2 p) {
            return b.local(p,bed ? std::min(bottom.y,b.ground(p)-1.6) : bottom.y);
        };
        auto p=xy(bottom,0),u=xy(top,0);
        auto prev=base(p);
        for (int i=1;i<=count;++i) {
            const auto v=xy(bottom,i%count),w=xy(top,i%count);
            const auto next=base(v);
            b.quad(prev,next,b.local(w,top.y),b.local(u,top.y),Builder::flat((p+v)*.5-q.c));
            p=v; u=w; prev=next;
        }
    };
    const double crownY=soffit-(b.lod==2 ? -.02 : .26);
    const double depth=std::clamp(.79+.007*height,.86,1.66);
    const double neck=std::min(head*.64,1.+.005*height);
    const double toe=std::min(2.5,height*.019);
    const double baseY=foot+std::min(1.74,.61+.012*height);
    const Ring base{baseY,depth+toe,neck+toe};
    const Ring capital{crownY-std::min(4.2,1.68+.021*height),depth,neck};

    const Ring foundation{baseY-.39,base.depth+.83,base.width+.83};
    b.m.surface=kSoffit;
    course({foot-1.55,foundation.depth,foundation.width},foundation,true);
    b.m.surface=kWall;
    course(foundation,base);
    const int sections=b.lod==0 ? std::clamp(int(height/19.),1,9) : 1;
    const auto section=[&](double t) {
        return Ring{glm::mix(base.y,capital.y,t),glm::mix(base.depth,depth,t),glm::mix(base.width,neck,t)};
    };
    for (int k=0;k<sections;++k) {
        b.m.surface=kWall;
        const double a=double(k)/sections,z=double(k+1)/sections;
        const auto joint=section(k+1==sections ? z : z-.013/sections);
        course(section(a),joint);
        if (k+1<sections) {
            b.m.surface={Material::Concrete,{.66f,.66f,.64f}};
            course(joint,section(z));
        }
    }

    // Haunched crosshead, with a projecting lip and two dark bearings.
    const double thickness=std::clamp(.52+height*.004,.58,.98);
    b.m.surface=kWall;
    course(capital,{crownY-thickness+.04,depth+.19,head-.12});
    b.box(q.c,along,side,depth+.27,head,crownY-thickness,crownY,true);
    if (b.lod==2) return;
    b.m.surface=kSoffit;
    b.box(q.c,along,side,depth+.32,head+.04,crownY-.22,crownY-.12,true);
    for (double sign:{-1.,1.}) {
        const auto p=q.c+side*(sign*b.halfWidth*.51);
        b.m.surface={Material::Rubber,{.13f,.145f,.16f}};
        b.box(p,along,side,.63,.52,crownY-.01,crownY+.17,false);
        b.m.surface=kPole;
        b.box(p,along,side,.72,.56,crownY+.16,soffit+.09,true);
    }
}

#pragma once

struct PierFork {
    glm::dvec2 at;
    double level;
    bool arm;
};

template<class Builder>
void ridgePier(Builder& b,const Station& q,bool twin=false,const PierFork* fork=nullptr) {
    const auto along=q.along(),side=glm::normalize(q.n);
    const bool arm=fork && fork->arm,stem=fork && !arm;
    const double soffit=stem ? fork->level : b.top(q,0.)-kDeckDepth;
    const double height=soffit-(arm ? fork->level : b.ground(q.c));
    if (height<.06) return;
    TerrainProbe terrain(b.plan.island());
    const auto seat=[&](glm::dvec2 p){return std::min(b.ground(p),terrain.height(p));};
    const double head=b.halfWidth-.24-(twin ? kBeamCentre : 0.);
    if (height<5.) {
        double base=seat(q.c);
        for (double x:{-1.08,1.08}) for (double z:{-.72,.72})
            base=std::min(base,seat(q.c+along*x+side*(head*z)));
        b.m.surface=kSoffit;
        b.box(q.c,along,side,1.08,head*.72,base-1.6,soffit-.21,true);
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
    const double crownY=soffit-(b.lod==2 ? -.02 : .26);
    const double capitalY=stem ? soffit : crownY-std::min(4.2,1.68+.021*height);
    const auto centre=[&](double y) {
        if (!arm) return q.c;
        return glm::mix(fork->at,q.c,std::clamp((y-fork->level)/(capitalY-fork->level),0.,1.));
    };
    const int count=b.lod==2 ? 4 : 8;
    const auto xy=[&](const Ring& ring,int i) {
        const auto corner=ring.corner(i,count);
        return centre(ring.y)+along*corner.x+side*corner.y;
    };
    const auto course=[&](Ring bottom,Ring top,double recess0=0.,double recess1=0.) {
        const auto base=[&](glm::dvec2 p) { return b.local(p,bottom.y); };
        auto p=xy(bottom,0),u=xy(top,0);
        auto prev=base(p);
        for (int i=1;i<=count;++i) {
            const auto v=xy(bottom,i%count),w=xy(top,i%count);
            const auto next=base(v);
            if ((recess0 || recess1) && (i&1))
                ridgePanel(b,p,v,u,w,bottom.y,top.y,recess0,recess1);
            else b.quad(prev,next,b.local(w,top.y),b.local(u,top.y),Builder::flat((p+v)*.5-centre(bottom.y)));
            p=v; u=w; prev=next;
        }
    };
    const double depth=std::clamp(.79+.007*height,.86,1.66)*(stem ? 1.35 : 1.);
    const double neck=std::min(head*(twin ? .58 : .64),1.+.005*height)*(stem ? 1.29 : 1.);
    const double toe=arm ? 0. : std::min(2.5,height*.019);
    Ring base{arm ? fork->level : 0.,depth+toe,neck+toe};
    const Ring capital{capitalY,depth,neck};

    if (!arm) {
        const Ring pad{0.,base.depth+.83,base.width+.83};
        const auto middle=seat(q.c);
        double foot=middle;
        for (int i=0;i<count;++i) foot=std::min(foot,seat(xy(pad,i)));
        base.y=foot+std::min(1.74,.61+.012*height);
        const bool hillside=b.ridge && middle>base.y;
        const Ring foundation{hillside ? foot-.15 : base.y-.39,pad.depth,pad.width};
        b.m.surface=kSoffit;
        course({foot-1.55,pad.depth,pad.width},foundation);
        b.m.surface=kWall;
        course(foundation,base);
    }
    const int sections=b.lod==0 ? std::clamp(int(height/19.),1,9) : 1;
    const auto section=[&](double t) {
        return Ring{glm::mix(base.y,capital.y,t),glm::mix(base.depth,depth,t),glm::mix(base.width,neck,t)};
    };
    const double shaft=capital.y-base.y;
    if (b.ridge && shaft>6.) {
        const double blend=std::min(.12,1.3/shaft);
        const double inset=std::min(.102,.06*depth);
        const double pitch=(1.-2.*blend)/sections;
        b.m.surface={Material::Concrete,kWall.tint*.85f};
        course(base,section(blend),0.,inset);
        for (int k=0;k<sections;++k) {
            // Alternating concrete lifts make the height legible without
            // another layer of coplanar faces at every construction joint.
            const float shade=k%2 ? .99f : .929f;
            b.m.surface={Material::Concrete,kWall.tint*shade};
            course(section(blend+k*pitch),section(blend+(k+1)*pitch),inset,inset);
        }
        b.m.surface=kSoffit;
        course(section(1.-blend),capital,inset,0.);
    } else for (int k=0;k<sections;++k) {
        b.m.surface=kWall;
        const double a=double(k)/sections,z=double(k+1)/sections;
        const auto joint=section(k+1==sections ? z : z-.013/sections);
        course(section(a),joint);
        if (k+1<sections) {
            b.m.surface={Material::Concrete,{.66f,.66f,.64f}};
            course(joint,section(z));
        }
    }

    if (stem) {
        b.m.surface=kWall;
        b.box(q.c,along,side,2.54,neck+.28,soffit-.94,soffit+.1,true);
        return;
    }
    const double thickness=std::clamp(.52+height*.004,.58,.98);
    b.m.surface=kWall;
    const Ring top{crownY-thickness+.04,depth+.19,head-.12};
    if (b.ridge) {
        const Ring shoulder{glm::mix(capital.y,top.y,.36),depth+.036,glm::mix(neck,top.width,.169)};
        b.m.surface={Material::Concrete,kWall.tint*.93f};
        course(capital,shoulder);
        b.m.surface=kWall;
        course(shoulder,top);
    } else course(capital,top);
    b.box(q.c,along,side,depth+.27,head,crownY-thickness,crownY,true);
    if (b.lod==2) return;
    b.m.surface=kSoffit;
    b.box(q.c,along,side,depth+.32,head+.04,crownY-.22,crownY-.12,true);
    for (double sign:{-1.,1.}) {
        const auto p=q.c+side*(sign*(twin ? kGirders[3]-kBeamCentre : b.halfWidth*.51));
        if (b.ridge) {
            b.m.surface={Material::Aluminum,{.31f,.345f,.38f}};
            b.box(p,along,side,.75,.585,crownY-.008,crownY+.053,false);
        }
        b.m.surface={Material::Rubber,{.13f,.145f,.16f}};
        b.box(p,along,side,.63,.52,crownY-.01,crownY+.17,false);
        b.m.surface=kPole;
        b.box(p,along,side,.72,.56,crownY+.16,soffit+.09,true);
    }
}

// Two adjacent support lines share a shaft over a deep valley. Each
// arm ends at the original surveyed station, keeping the girder spans
// unchanged. The cell containing the centre owns the entire fork.
template<class Builder>
bool pairedPiers(Builder& b,const town::Road& r,double first,double last) {
    const auto a=Builder::stationAt(r,first),d=Builder::stationAt(r,last);
    auto mid=Builder::stationAt(r,.5*(first+last));
    const auto low=std::min(b.top(a,0.),b.top(d,0.))-kDeckDepth;
    const auto height=low-std::max({b.ground(mid.c),b.ground(a.c),b.ground(d.c)});
    if (height<42. || glm::dot(a.n,d.n)<.985 || last-first<22.) return false;
    if (!b.owns(mid.c)) return true;
    const auto y=low-std::clamp(.28*height,19.,31.);
    const auto axis=mid.along();
    for (double offset:{-kBeamCentre,kBeamCentre}) {
        auto q=mid;
        q.c+=mid.n*offset;
        const PierFork stem{q.c,y,false};
        ridgePier(b,q,true,&stem);
        for (const auto& tip:{a,d}) {
            auto end=tip;
            end.c+=tip.n*offset;
            const PierFork arm{q.c+axis*(tip.s<mid.s ? -1.08 : 1.08),y,true};
            ridgePier(b,end,true,&arm);
        }
    }
    return true;
}

template<class Builder>
void ridgeSupports(Builder& b,const town::Road& r,const LocalChainage& local) {
    const auto& piers=b.v.piers;
    for (std::size_t i=0;i<piers.size();++i) {
        const auto s=piers[i];
        if (b.valley && i%2 && i+2<piers.size()) {
            const auto t=piers[i+1];
            if (t<local.first || s>local.last || pairedPiers(b,r,s,t)) { ++i; continue; }
        }
        if (local.contains(s)) b.pier(r,s);
    }
}

template<class Builder>
void ridgeAbutment(Builder& b,const Station& q,glm::dvec2 inland) {
    const auto normal=glm::normalize(q.n);
    const auto axis=q.along()*(glm::dot(q.along(),inland)>0. ? 1. : -1.);
    const auto centre=q.c+axis*.35;
    const double top=b.top(q,0.)-.38;
    const double width=b.halfWidth-.06;
    TerrainProbe terrain(b.plan.island());
    double foot=top-.94;
    for (double d:{-1.,0.,1.}) for (double side:{-1.,0.,1.}) {
        const auto p=centre+axis*d+normal*(side*width);
        foot=std::min({foot,b.ground(p),terrain.height(p)});
    }
    const double base=foot-.55;
    b.m.surface=kWall;
    b.box(centre,axis,normal,.91,width,base,top,true);
    if (b.lod==2 || top-foot<1.38) return;
    b.m.surface=kSoffit;
    b.box(centre,axis,normal,1.,width+.075,top-.69,top-.49,true);
}

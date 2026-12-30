#pragma once

#include "gen/formula_controls.hpp"

namespace gen::formula::detail {

struct Colours {
    Surface panel, edge;
    int number;
};

// A folded multi-element aerofoil. Each span has its own incidence and
// chord, so the endplates can sweep up clear of the track and the tyres.
inline void blade(Out& out,float x0,float x1,V root,V tip,Surface finish) {
    // Points are the rear height, rear Z and chord. The leading edge drops
    // progressively on the longer sections.
    const auto at=[](float x,V a,float side,float d) {
        return V(x,a.x-side*a.z*.29f+d*.012f,a.y+a.z*side);
    };
    hexa(out,{at(x0,root,0,-1),at(x0,root,1,-1),at(x1,tip,1,-1),at(x1,tip,0,-1),
              at(x0,root,0,1),at(x0,root,1,1),at(x1,tip,1,1),at(x1,tip,0,1)},finish);
}

inline void wings(Out& out,Colours c,bool close) {
    for (float s:{-1.f,1.f}) {
        // The narrow pylons and the low front wing leave room for steering lock.
        rod(out,{s*.077f,.229f,2.357f},{s*.087f,.112f,2.47f},.018f,carbon);
        blade(out,0,s*.412f,{.127f,2.396f,.244f},{.145f,2.37f,.225f},paintwork);
        blade(out,s*.412f,s*.995f,{.145f,2.37f,.225f},{.198f,2.277f,.202f},paintwork);
        blade(out,s*.114f,s*.992f,{.186f,2.279f,.114f},{.259f,2.164f,.122f},c.panel);
        panel(out,{{s*.988f,.084f},{s*.988f,.345f},{2.103f,2.548f},{2.106f,2.293f},.024f,.024f,true},paintwork,false);
        panel(out,{{s*.575f,.393f},{s*.575f,.974f},{-2.345f,-2.131f},{-2.63f,-2.149f},.022f,.022f,true},c.panel,false);
        blade(out,0,s*.567f,{.479f,-2.392f,.189f},{.459f,-2.398f,.194f},carbon);
        rod(out,{s*.134f,.385f,-2.043f},{s*.138f,.876f,-2.402f},.023f,graphite);
        if (!close) continue;
        blade(out,s*.177f,s*.987f,{.248f,2.189f,.092f},{.321f,2.092f,.106f},paintwork);
        blade(out,s*.639f,s*.987f,{.325f,2.266f,.137f},{.365f,2.242f,.098f},c.panel);
        for (float x:{.65f,.91f}) rod(out,{s*x,.148f,2.348f},{s*x,.328f,2.289f},.008f,carbon);
        rod(out,{s*.988f,.079f,2.112f},{s*.988f,.079f,2.541f},.01f,carbon);
        rod(out,{s*.998f,.278f,2.107f},{s*.998f,.153f,2.43f},.005f,c.edge);
        rod(out,{s*.587f,.946f,-2.62f},{s*.587f,.946f,-2.15f},.006f,c.edge);
        for (int i=0;i<4;++i)
            rod(out,{s*.588f,.821f-.038f*i,-2.524f+.02f*i},
                    {s*.588f,.878f-.038f*i,-2.29f+.02f*i},.009f,carbon);
        rod(out,{s*.376f,.826f,-2.383f},{s*.368f,.94f,-2.566f},.006f,alloy);
        rod(out,{s*.147f,.746f,-2.305f},{s*.302f,.825f,-2.41f},.008f,graphite);
    }
    blade(out,-.569f,.569f,{.856f,-2.464f,.297f},{.856f,-2.464f,.297f},paintwork);
    blade(out,-.569f,.569f,{.954f,-2.638f,.187f},{.954f,-2.638f,.187f},carbon);
    box(out,{0,.968f,-2.631f},{.571f,.009f,.009f},c.panel);
}

// Sample the cross-sections once. Finite differences along and around the
// shell keep the highlights smooth even where a stripe changes material.
template<std::size_t N>
void stripedShell(Out& out,const Ring (&rings)[N],int n,float side,const auto& at,const auto& finish) {
    std::vector<std::array<V,N>> point(n),normal(n);
    const auto centre=[&](Ring r) { return V{side*r.cx,r.cy,r.z}; };
    for (int i=0;i<n;++i) for (std::size_t k=0;k<N;++k) point[i][k]=at(rings[k],i);
    for (int i=0;i<n;++i) for (std::size_t k=0;k<N;++k) {
        const auto across=point[(i+1)%n][k]-point[(i+n-1)%n][k];
        const auto along=point[i][k+1<N?k+1:k]-point[i][k>0?k-1:k];
        const auto v=glm::normalize(glm::cross(across,along));
        normal[i][k]=glm::dot(v,point[i][k]-centre(rings[k]))>0.f ? v : -v;
    }
    for (int i=0;i<n;++i) {
        const int j=(i+1)%n;
        for (std::size_t k=1;k<N;++k) {
            const V p[]{point[i][k-1],point[j][k-1],point[j][k],point[i][k]};
            const V m[]{normal[i][k-1],normal[j][k-1],normal[j][k],normal[i][k]};
            const auto face=[&](int a,int b,int c) {
                if (glm::dot(glm::cross(p[b]-p[a],p[c]-p[a]),m[a])<0.f) std::swap(b,c);
                for (int index:{a,b,c}) push(out,p[index],m[index],finish(i));
            };
            face(0,1,2);
            face(2,3,0);
        }
        tri(out,point[i][0],point[j][0],centre(rings[0]),centre(rings[1]),carbon);
        tri(out,point[i][N-1],point[j][N-1],centre(rings[N-1]),centre(rings[N-2]),paintwork);
    }
}

// Make the nose stripe a strip of the actual shell. An overlaid decal at
// this grazing angle can shimmer near the driver or disappear into the nose.
inline void nose(Out& out,Colours c,bool close) {
    const Ring rings[]{{.438f,.495f,.321f,.206f},{.62f,.491f,.304f,.186f},
                       {1.08f,.48f,.229f,.133f},{1.72f,.426f,.158f,.105f},
                       {2.274f,.288f,.108f,.082f},{2.488f,.233f,.081f,.063f},
                       {2.524f,.23f,.063f,.038f}};
    const int n=close ? 32 : 16;
    stripedShell(out,rings,n,1.f,[&](Ring r,int i) {
        const float a=tau*i/n;
        return V{r.rx*std::sin(a),r.cy+r.ry*std::cos(a),r.z};
    },[&](int i) {
        const float x=std::min(i+.5f,n-i-.5f)*32.f/n;
        return x<2.f ? c.panel : close && x<3.f ? c.edge : x>11.f ? carbon : paintwork;
    });
}

// The same number faces forwards on the nose and outwards on each endplate.
inline void raceNumber(Out& out,Colours c,float s) {
    const int segments[]{63,6,91,79,102,109,125,7,127,111};
    const V centre=s ? V(s*.59f,.56f,-2.285f) : V(0,.592f,1.27f);
    const V right=s ? V(0,0,-s*.75f) : V(.49f,0,0);
    const V up=s ? V(0,.75f,0) : V(0,.128125f,-1);
    for (int n=0;n<2;++n) {
        const int digit=n==0 ? c.number/10 : c.number%10;
        const auto bar=[&](int bit,float y,float x,bool vertical) {
            if (!(segments[digit]&(1<<bit))) return;
            const auto p=centre+right*(.146f*(n-.5f)+x)+up*y;
            addQuad(out,p,right*(vertical ? .011f : .042f),up*(vertical ? .032f : .011f),paintwork);
        };
        bar(0,.089f,0,false); bar(3,-.089f,0,false); bar(6,0,0,false);
        bar(1,.044f,.054f,true); bar(2,-.044f,.054f,true);
        bar(4,-.044f,-.054f,true); bar(5,.044f,-.054f,true);
    }
}

// Upswept side intakes. The inlet top runs nearly flat as the floor is
// pinched in below it. A stripe wraps the outer edge of the moulded panel.
inline void pod(Out& out,Colours c,bool close,float s) {
    const Ring path[]{{-1.62f,.215f,.097f,.086f,.246f},{-1.07f,.258f,.18f,.128f,.339f},
                      {-.473f,.313f,.239f,.203f,.455f},{.043f,.376f,.229f,.219f,.52f},
                      {.28f,.42f,.211f,.167f,.52f},{.34f,.434f,.199f,.138f,.514f}};
    const int n=close ? 32 : 16;
    stripedShell(out,path,n,s,[&](Ring r,int i) {
        const float a=tau*i/n;
        const auto shape=[](float v) { return std::copysign(std::pow(std::abs(v),.62f),v); };
        const float y=shape(std::sin(a));
        const float x=r.cx+r.rx*shape(std::cos(a))*(1.f+.17f*y);
        return V{s*x,r.cy+r.ry*y,r.z};
    },[&](int i) { return i<2*n/16 ? c.panel : i==n-1 ? c.edge : paintwork; });
}

inline void sidepods(Out& out,Colours c,bool close) {
    // A flat floor ending in a rising diffuser, with a pinched waist ahead
    // of the rear wheels and a clean, recessed inlet on either side.
    box(out,{0,.09f,-.17f},{.764f,.018f,.927f},carbon);
    panel(out,{{0,.09f},{.51f,.09f},{-1.904f,-1.043f},{-1.882f,-1.043f},.032f,.032f},carbon);
    blade(out,-.512f,.512f,{.234f,-2.311f,.462f},{.234f,-2.311f,.462f},carbon);
    const int seg=close ? 24 : 10;
    for (float s:{-1.f,1.f}) {
        pod(out,c,close,s);
        tube(out,{{.334f,.434f,.183f,.123f,s*.514f},{.349f,.438f,.169f,.106f,s*.514f}},carbon,seg);
        tube(out,{{.348f,.44f,.153f,.098f,s*.515f},{.353f,.44f,.148f,.092f,s*.515f}},dark,seg);
        panel(out,{{s*.75f,.08f},{s*.752f,.212f},{-.95f,.754f},{-.55f,.591f},.017f,.012f,true},c.panel,false);
        panel(out,{{s*.519f,.111f},{s*.298f,.438f},{-1.44f,-.63f},{-1.29f,-.445f},.028f,.018f,true},paintwork,false);
        panel(out,{{s*.476f,.146f},{s*.679f,.561f},{.367f,.737f},{.348f,.494f},.021f,.017f,true},c.panel,false);
        if (!close) continue;
        rod(out,{s*.77f,.081f,-.978f},{s*.77f,.081f,.743f},.008f,graphite);
        rod(out,{s*.757f,.131f,-.905f},{s*.757f,.131f,.702f},.01f,c.edge);
        for (int i=0;i<5;++i) {
            const float z=-.072f*i;
            rod(out,{s*.409f,.581f+.165f*z,z},{s*.599f,.582f+.165f*z,z-.047f},.015f,carbon);
            rod(out,{s*.426f,.599f+.165f*z,z},{s*.573f,.599f+.165f*z,z-.043f},.004f,graphite);
            rod(out,{s*(.415f+.05f*i),.367f,.356f},{s*(.415f+.05f*i),.508f,.356f},.004f,graphite);
            panel(out,{{s*(.063f+.103f*i),.086f},{s*(.063f+.103f*i),.223f},
                       {-2.271f,-1.892f},{-2.316f,-2.274f},.011f,.011f,true},carbon,false);
        }
        for (int i=0;i<3;++i)
            rod(out,{s*(.526f+i*.054f),.109f,.425f},{s*(.533f+i*.062f),.217f,.736f},.013f,carbon);
    }
}

inline void tail(Out& out,Colours c,bool close) {
    const int seg=close ? 22 : 10;
    tube(out,{{-2.168f,.354f,.155f,.132f},{-1.69f,.382f,.232f,.163f},
              {-1.23f,.421f,.254f,.202f},{-.776f,.478f,.318f,.281f},
              {-.598f,.491f,.319f,.34f}},paintwork,seg);
    panel(out,{{0,.544f},{0,1.035f},{-1.912f,-.711f},{-1.206f,-.721f},.031f,.031f,true},c.panel,false);
    tube(out,{{-1.456f,.573f,.071f,.086f},{-1.231f,.596f,.12f,.112f},
              {-.93f,.839f,.142f,.141f},{-.763f,.935f,.147f,.169f},
              {-.627f,.971f,.131f,.128f}},paintwork,seg);
    tube(out,{{-.631f,.978f,.114f,.106f},{-.61f,.981f,.106f,.094f}},carbon,seg);
    tube(out,{{-.614f,.982f,.097f,.083f},{-.606f,.982f,.092f,.077f}},dark,seg);
    tube(out,{{-2.281f,.336f,.084f,.078f},{-2.171f,.35f,.078f,.069f},
              {-2.067f,.348f,.083f,.076f}},alloy,seg);
    tube(out,{{-2.287f,.336f,.071f,.067f},{-2.278f,.336f,.068f,.061f}},dark,seg);
    box(out,{0,.277f,-2.302f},{.067f,.059f,.027f},carbon);
    box(out,{0,.277f,-2.332f},{.059f,.047f,.005f},red);
    if (!close) return;
    for (float s:{-1.f,1.f}) {
        raceNumber(out,c,s);
        rod(out,{s*.141f,.797f,-.701f},{s*.214f,.628f,-.651f},.018f,c.panel);
        rod(out,{s*.115f,.273f,-2.163f},{s*.078f,.257f,-2.295f},.011f,graphite);
        rod(out,{s*.109f,.33f,-2.162f},{s*.103f,.37f,-2.206f},.012f,alloy);
        for (int i=0;i<3;++i)
            box(out,{s*(i+.5f)*.016f,.277f,-2.338f},{.001f,.045f,.001f},carbon);
    }
}

inline void suspension(Out& out,bool close) {
    for (float s:{-1.f,1.f}) for (float end:{-1.f,1.f}) {
        const float z=end*axle;
        for (float arm:{-1.f,1.f}) {
            const float za=z+.33f*arm;
            rod(out,{s*.116f,.419f,za},{s*.735f,.411f,z},.014f,carbon);
            rod(out,{s*.117f,.289f,za},{s*.738f,.253f,z},.019f,carbon);
        }
        rod(out,{s*.137f,.482f,z-.207f},{s*.731f,.234f,z-.056f},.014f,graphite);
        if (!close) continue;
        rod(out,{s*.109f,.376f,z+.103f},{s*.747f,.335f,z+.124f},.011f,graphite);
        rod(out,{s*.53f,.348f,z+.114f},{s*.631f,.342f,z+.119f},.012f,alloy);
        rod(out,{s*.468f,.34f,z-.124f},{s*.538f,.319f,z-.107f},.016f,alloy);
        if (end<0) rod(out,{s*.08f,.359f,z},{s*.699f,.348f,z},.028f,graphite);
        tube(out,{{z-.067f,.332f,.049f,.059f,s*.618f},{z+.136f,.342f,.055f,.087f,s*.598f}},carbon,12);
        tube(out,{{z+.13f,.342f,.046f,.074f,s*.6f},{z+.141f,.342f,.044f,.071f,s*.6f}},dark,12);
    }
}

}

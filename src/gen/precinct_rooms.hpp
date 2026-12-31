#pragma once

#include "gen/police_station.hpp"

namespace gen::station {

inline InteriorLayout rooms(const InteriorPlan& plan,int index) {
    InteriorLayout out;
    const auto& floor=plan.floors[index];
    const auto b=floor.bounds.inset(.38f);
    const auto y=index ? floor.base : plan.door.y;
    const bool headquarters=plan.facility==Facility::Headquarters;
    const float s=plan.stairs->centre().x<0 ? 1.f : -1.f;
    const auto dark=Surface{Material::TrimPaint,{.059f,.082f,.122f}};
    const auto navy=Surface{Material::TrimPaint,{.082f,.188f,.362f}};
    const auto ivory=Surface{Material::TrimPaint,{.838f,.831f,.764f}};
    const auto desk=Surface{Material::TrimPaint,{.453f,.296f,.178f}};
    const auto part=[&](float x,float z,float w,float d,float low,float high,Surface finish,bool solid=false) {
        const auto side=s*x;
        out.parts.push_back({{side-w,y+low,z-d},{side+w,y+high,z+d},finish,solid});
    };
    const auto steel=Surface{Material::Aluminum,{.38f,.419f,.461f}};
    const auto brass=Surface{Material::Aluminum,{.926f,.691f,.312f}};
    const auto teal=Surface{Material::Cloth,{.102f,.254f,.273f}};
    const auto lit=Surface{Material::Lamp,{1.974f,1.832f,1.462f}};
    const auto walnut=Surface{Material::TrimPaint,{.347f,.201f,.137f}};

    const auto pot=[&](float x,float z,float scale) {
        part(x,z,.301f*scale,.301f*scale,0,.487f*scale,ivory,true);
        part(x,z,.315f*scale,.315f*scale,.421f*scale,.487f*scale,brass);
        if (!index) {
            out.trees.push_back({s*x,y+.485f*scale,z});
            return;
        }
        part(x,z,.04f*scale,.04f*scale,.487f*scale,1.462f*scale,walnut);
        for (int j=-1;j<=1;++j) {
            const float dx=.207f*scale*j;
            const auto leaf=Surface{Material::TrimPaint,{.142f,.332f-.053f*j,.171f}};
            part(x+dx,z+.53f*dx,.157f*scale,.231f*scale,(j ? .76f : 1.06f)*scale,
                 (j ? 1.447f+.107f*j : 1.86f)*scale,leaf);
        }
    };
    const auto folders=[&](float x,float z,float base) {
        for (int i=0;i<4;++i) {
            const float h=base+.032f*i;
            part(x+.014f*i,z,.122f,.157f,h,h+.029f,i%2 ? ivory : brass);
        }
    };
    const auto files=[&](float x,float z) {
        part(x,z,.692f,.286f,0,1.872f,steel,true);
        for (int j=0;j<4;++j) {
            const auto h=.278f+j*.421f;
            part(x,z+.294f,.658f,.021f,h-.191f,h+.191f,navy);
            part(x,z+.326f,.159f,.016f,h+.068f,h+.11f,brass);
            part(x+.429f,z+.323f,.153f,.013f,h-.059f,h+.056f,ivory);
        }
    };
    const auto chair=[&](float x,float z,float face,bool officer=true) {
        part(x,z,.257f,.23f,.34f,.45f,navy,true);
        out.seats.push_back({{s*x,y+.45f,z},{0,face},officer});
        part(x,z-face*.229f,.257f,.058f,.41f,.93f,navy,true);
        part(x,z,.042f,.042f,0,.37f,dark);
        part(x,z,.215f,.221f,0,.04f,dark);
    };
    const auto workstation=[&](float x,float z) {
        part(x,z,1.05f,.52f,.72f,.81f,desk,true);
        for (float side:{-1.f,1.f}) part(x+side*.93f,z,.049f,.43f,0,.72f,dark,true);
        for (float dx:{-.41f,.41f}) {
            part(x+dx,z-.16f,.055f,.046f,.81f,1.05f,dark);
            part(x+dx,z-.16f,.387f,.038f,.942f,1.453f,dark);
            part(x+dx,z-.113f,.356f,.012f,.967f,1.425f,navy);
            for (int i=0;i<5;++i) {
                const float h=.999f+i*.093f;
                part(x+dx-.06f,z-.097f,.18f+.07f*(i%3),.007f,h,h+.025f,ivory);
            }
        }
        part(x,z+.24f,.27f,.096f,.81f,.835f,dark);
        chair(x,z+.908f,-1);
    };
    out.rooms.push_back({index ? RoomUse::Dispatch : RoomUse::Lobby,b});
    if (!index) {
        const Reception r(plan);
        const float span=r.span,cx=r.x,z=r.z;
        // A low counter over a navy inset, polished rail and side shelf.
        // Set the terminal to the side so the visitor faces the desk officer.
        part(cx,z,span-.132f,.41f,.112f,.92f,navy,true);
        part(cx,z,span+.055f,.46f,.92f,1.003f,ivory,true);
        part(cx,z+.421f,span,.013f,.129f,.173f,brass);
        part(cx,z+.421f,span,.013f,.844f,.873f,brass);
        part(cx,z+.422f,span,.024f,0,.117f,steel);
        for (auto sign:{-1.f,1.f}) {
            const float edge=cx+sign*(span-.136f);
            part(edge,z,.136f,.434f,.117f,.92f,walnut,true);
            for (float dx:{-.086f,0.f,.086f}) part(edge+dx,z+.433f,.03f,.013f,.143f,.924f,desk);
        }
        const float terminal=cx+std::min(.89f,.56f*span);
        part(terminal,z-.11f,.227f,.174f,1.f,1.041f,dark);
        part(terminal,z-.108f,.046f,.044f,1.032f,1.261f,dark);
        part(terminal,z-.126f,.314f,.04f,1.13f,1.559f,dark);
        part(terminal,z-.083f,.137f,.012f,1.314f,1.348f,steel);
        part(terminal,z-.173f,.288f,.011f,1.15f,1.536f,navy);
        part(cx+.24f,z-.252f,.24f,.101f,1.f,1.035f,dark);
        folders(cx-.897f,z+.14f,1.004f);
        chair(cx,z-1.08f,1.f);
        // Slatted backdrop, uplighting and an enamel crest.
        const float back=z-2.07f;
        part(cx,back,span,.079f,0,3.326f,walnut,true);
        part(cx,back+.081f,span*.811f,.027f,1.095f,3.182f,navy);
        part(cx,back+.118f,span,.045f,3.151f,3.254f,brass);
        part(cx,back+.159f,span,.025f,3.109f,3.151f,lit);
        part(cx,back+.091f,span,.046f,.851f,.946f,brass);
        for (float sign:{-1.f,1.f}) {
            for (int j=0;j<4;++j) {
                const auto x=cx+sign*span*(.846f+.046f*j);
                part(x,back+.094f,.027f,.036f,.962f,3.11f,desk);
            }
        }
        if (headquarters) {
            pot(cx+span+1.62f,z-.61f,1.31f);
            pot(-7.12f,b.max.y-2.442f,1.26f);
            for (int i=0;i<4;++i) chair(-2.2f-.73f*i,b.max.y-1.77f,-1.f,false);
            part(-4.f,b.max.y-3.54f,1.6f,.37f,0,.47f,desk,true);
            part(-4.f,b.max.y-3.54f,1.64f,.4f,.47f,.54f,ivory);
            folders(-4.83f,b.max.y-3.54f,.541f);
            folders(-3.16f,b.max.y-3.54f,.541f);
            part(-4.f,b.max.y-2.6f,2.4f,1.69f,.003f,.023f,teal);
            const float screen=b.max.y-6.273f;
            for (float side:{-1.f,1.f}) {
                const auto length=b.max.x-2.f;
                const auto centre=side*(2.f+length*.5f);
                part(centre,screen,length*.5f,.081f,0,3.547f,ivory,true);
                part(centre,screen+.085f,length*.5f,.041f,.12f,.892f,desk);
                part(centre,screen+.117f,length*.5f,.032f,.87f,.934f,brass);
                part(centre,screen+.104f,length*.5f,.042f,3.297f,3.541f,navy);
                for (float x=2.1f;x<b.max.x;x+=2.38f)
                    part(side*x,screen+.086f,.061f,.081f,0,3.33f,walnut);
            }
            // Colour-coded public notices beside the waiting seats.
            part(-5.31f,screen+.151f,2.35f,.078f,1.242f,2.862f,navy);
            for (int j=0;j<7;++j) {
                const float x=-7.312f+j*.663f;
                const float h=2.26f-.211f*(j%3);
                part(x,screen+.242f,.261f,.023f,h-.36f,h+.34f,ivory);
                part(x,screen+.269f,.25f,.025f,h+.204f,h+.329f,j%2 ? desk : teal);
                for (int k=0;k<4;++k) {
                    const float t=h+.116f-k*.095f;
                    part(x-.039f,screen+.289f,.153f,.013f,t,t+.033f,dark);
                }
            }
        }
    }
    const float front=b.max.y-(index ? 1.80f : headquarters ? 8.547f : 5.94f);
    const auto meeting=[&](float x,float z) {
        part(x,z,2.184f,.573f,.737f,.832f,walnut,true);
        for (auto sign:{-1.f,1.f}) {
            part(x+1.79f*sign,z,.079f,.501f,0,.733f,steel,true);
            for (float dx:{-1.42f,-.46f,.46f,1.42f}) chair(x+dx,z+sign*1.042f,-sign);
        }
        folders(x+1.736f,z,.833f);
        part(x-.271f,z,.42f,.315f,.832f,.861f,ivory);
        part(x-.32f,z,.237f,.203f,.862f,.884f,teal);
    };
    if (headquarters && (index==2 || index==4)) {
        const auto z=b.max.y-4.61f;
        part(5.96f,z,3.54f,3.103f,.003f,.019f,teal);
        meeting(5.96f,z);
        part(5.96f,z-2.52f,2.39f,.075f,0,2.75f,navy,true);
        part(5.96f,z-2.421f,2.237f,.036f,.867f,2.593f,ivory);
        for (int i=0;i<5;++i) {
            const float top=2.28f-.247f*i;
            part(5.074f,z-2.37f,.89f-.084f*i,.026f,top,top+.077f,teal);
        }
        for (int j=0;j<4;++j)
            part(6.492f+j*.347f,z-2.37f,.13f,.026f,1.153f,1.384f+j*.286f,j%2 ? desk : brass);
        pot(9.543f,z-1.73f,1.2f);
    }
    if (headquarters && (index==3 || index==4))
        for (float z=b.max.y-1.086f;z>b.min.y+8.611f;z-=2.519f)
            for (float x=2.91f;x<b.max.x-1.081f;x+=1.437f) files(-x,z);
    if (headquarters && (index==0 || index==3))
        for (float x=2.875f;x<b.max.x-1.08f;x+=1.438f) files(x,b.min.y+.381f);
    int row=0;
    for (float z=front;z>b.min.y+(headquarters ? 2.64f : 1.32f);z-=3.463f,++row) {
        for (float x=2.92f;x<b.max.x-1.21f;x+=3.752f) {
            if (!(headquarters && (index==2 || index==4) && z>b.max.y-8.843f)) {
                if (headquarters && row%3==1 && x>7.f) files(x,z);
                else workstation(x,z);
            }
            if (headquarters && index!=3 && index!=4 && z>b.min.y+7.82f) workstation(-x,z);
        }
    }
    return out;
}

}

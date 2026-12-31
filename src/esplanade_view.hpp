#pragma once

#include "esplanade.hpp"
#include "plan.hpp"
#include "view_catalogue.hpp"

#include <optional>
#include <string_view>

namespace views {
namespace avenues {
using namespace town::esplanade;

struct Scene {
    Block block;
    int side;
};

inline std::optional<Scene> find(const town::Plan& plan,std::string_view view) {
    std::optional<Scene> best;
    const auto centre=plan.startCentre();
    const bool curb=view=="esplanade-curb" || view=="esplanade-curb-air";
    auto accept=[&](Row a,Row b) {
        if (curb) return a.curb && a.style==Style::Angled && a.style!=b.style;
        if (a.curb) return false;
        if (view=="esplanade-double") return a.parking() && b.parking();
        if (view=="esplanade-angled") return a.style==Style::Angled;
        if (view=="esplanade-steep") return a.style==Style::Steep;
        if (view=="esplanade-parallel") return a.style==Style::Parallel;
        if (view=="esplanade-square") return a.style==Style::Perpendicular;
        return !a.parking() && !b.parking();
    };
    double score=-1.e9;
    for (int ring=0;ring<=2 && !best;++ring) {
        for (int x=-ring;x<=ring;++x) for (int z=-ring;z<=ring;++z) {
            if (std::max(std::abs(x),std::abs(z))!=ring) continue;
            const auto net=plan.roadLayout(town::layoutAt(centre)+glm::ivec2(x,z));
            if (!net) continue;
            for (const auto& road:net->roads) {
                if (!divided(road)) continue;
                for (std::size_t i=1;i<road.pts.size();++i) {
                    const Block b(road.pts[i-1],road.pts[i],curbside(road));
                    if (b.length<28.) continue;
                    const double value=std::min(b.length,84.)-.0007*glm::distance(b.from,centre);
                    for (int side:{1,-1}) {
                        if (value<=score || !accept(b.row(side),b.row(-side))) continue;
                        score=value;
                        best=Scene{b,side};
                    }
                }
            }
        }
    }
    return best;
}
}

inline View esplanadeView(View view,const town::Plan& plan) {
    const std::string_view name=view.name;
    const auto scene=avenues::find(plan,name);
    if (!scene) return view;
    const auto& b=scene->block;
    const auto at=[&](double t,double d,double height) {
        const auto p=b.at(t,d);
        return glm::vec3(p.x,height,p.y);
    };
    if (name=="esplanade-curb") {
        view.pos=at(-4.5,scene->side*1.6,8.35);
        view.target=at(13.,scene->side*9.5,1.12);
    } else if (name=="esplanade-air" || name=="esplanade-curb-air") {
        view.pos=at(-22.,10.,46.);
        view.target=at(b.length*.5,0.,0.);
    } else if (name=="esplanade") {
        view.pos=at(2.4,-.54,1.96);
        view.target=at(34.,.6,1.9);
    } else if (name=="esplanade-drive") {
        view.pos=at(-4.,b.travel(),2.);
        view.target=at(42.,b.travel(),1.9);
    } else {
        const int side=scene->side;
        const bool both=name=="esplanade-double";
        const auto row=b.row(side);
        const auto middle=.5*(row.start(0)+row.end(0));
        view.pos=both ? at(-6.,side*4.,32.) : at(middle-4.7,side*11.4,10.6);
        view.target=both ? at(23.,0.,.5) : at(middle,side*4.8,.7);
    }
    return view;
}
}

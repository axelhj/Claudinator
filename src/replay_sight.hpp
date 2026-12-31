#pragma once

#include "gen/colliders.hpp"
#include "replay_tape.hpp"

namespace replay {

// Search only once on entry. Test the line to the blast at contact and
// shortly afterwards, when a fast aircraft may already have moved 80 m.
// Keep the correction constant for the entire replay, even during seeks.
inline glm::vec3 strikeHeading(const town::Plan& plan,const Tape& tape,const Impact& hit,double clearance) {
    const auto at=tape.sample(hit.time);
    const auto after=tape.sample(hit.time+.27).subject().at-at.subject().at;
    const glm::dvec2 travel(after.x,after.z);
    const auto& land=plan.island();
    const glm::dvec2 centre(hit.at.x,hit.at.z);
    struct Obstacle { glm::dvec2 centre; double radius,top; };
    std::vector<Obstacle> obstacles;
    const auto low=grid::cellAt(centre.x-112.,centre.y-112.);
    const auto high=grid::cellAt(centre.x+112.,centre.y+112.);
    for (int x=low.x;x<=high.x;++x) for (int z=low.z;z<=high.z;++z) {
        const grid::CellCoord cell{x,z};
        if (!plan.bounds().contains(cell)) continue;
        const auto local=grid::cellOrigin(cell)-centre;
        const auto c=gen::cellColliders(plan,cell);
        for (const auto& t:c.trees) {
            const auto v=local+glm::dvec2(t.base.x,t.base.z);
            if (glm::length(v)<125.) obstacles.push_back({v,2.*t.crown+1.,t.base.y+t.tip()});
        }
        for (const auto& b:c.boxes) {
            const auto v=local+glm::dvec2(b.centre.x,b.centre.z);
            const double r=glm::length(glm::dvec2(b.half.x,b.half.z));
            if (glm::length(v)<125.+r && glm::length(v)>r)
                obstacles.push_back({v,r,b.centre.y+b.half.y});
        }
    }

    const auto blocked=[&](glm::dvec2 offset) {
        const auto p=centre+offset;
        const double range=glm::length(offset);
        if (range<22.) return 80.;
        const double eye=clearance+std::max({0.,land.ground(p),land.inlandWaterLevel(p).value_or(0.)});
        const auto height=[&](double f){return std::lerp(hit.at.y+3.,eye,f);};
        double penalty=std::max(0.,range-92.)*.04;
        for (int i=1;i<12;++i) {
            const double f=double(i)/12.;
            if (land.ground(centre+f*offset)>height(f)-.75) penalty+=3.;
        }
        for (auto& obj:obstacles) {
            const double f=std::clamp(glm::dot(obj.centre,offset)/(range*range),0.,1.);
            if (f<.07 || obj.top<height(f)-1.) continue;
            const double d=glm::distance(obj.centre,f*offset);
            if (d<obj.radius+2.) penalty+=(1.+8.*f)*std::min(1.,(obj.radius+2.-d)*.5);
        }
        return penalty;
    };

    double best=1.e30;
    auto choice=at.subject().forward;
    const double heading=std::atan2(choice.z,choice.x);
    for (int i=-12;i<12;++i) {
        const double angle=heading+i*glm::radians(15.);
        const glm::dvec2 f(std::cos(angle),std::sin(angle));
        const auto offset=-65.*f+38.*glm::dvec2(-f.y,f.x);
        const double score=blocked(offset)+blocked(offset+travel)+.12*std::abs(i);
        if (score<best) {
            best=score;
            choice={float(f.x),0,float(f.y)};
        }
        if (score==0.) break;
    }
    return choice;
}

}

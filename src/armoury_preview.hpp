#pragma once

#include "gen/weapon.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace weapons::shop {

// A small orthographic turntable from the real inventory mesh. No
// additional render target or offscreen camera in the street renderer.
struct Triangle {
    std::array<glm::vec2,3> points;
    float depth;
    glm::vec3 colour;
};

class Preview {
    std::vector<Vertex> source_;
    std::vector<Triangle> triangles_;
    Id current_=Id::Count;
public:
    const auto& project(Id id,float t) {
        if (current_!=id) {
            current_=id;
            auto model=gen::weaponParts(id);
            source_=std::move(model.body);
            source_.insert(source_.end(),model.barrels.begin(),model.barrels.end());
        }
        triangles_.clear();
        // Keep the side profile legible through the turn.
        const float yaw=1.38f+.39f*std::sin(t*.72f);
        const auto pitch=glm::rotate(glm::mat4(1),.213f,glm::vec3(1,0,0));
        const auto pose=glm::mat3(glm::rotate(pitch,yaw,glm::vec3(0,1,0)));
        glm::vec2 lo(1.e5f),hi(-1.e5f);
        for (std::size_t i=0;i+2<source_.size();i+=3) {
            Triangle tri{};
            for (int j=0;j<3;++j) {
                const auto p=pose*source_[i+j].pos;
                const glm::vec2 point(p.x,-p.y);
                lo=glm::min(lo,point);
                hi=glm::max(hi,point);
                tri.points[j]=point;
                tri.depth+=p.z;
            }
            const auto v=tri.points[1]-tri.points[0],w=tri.points[2]-tri.points[0];
            if (v.x*w.y-v.y*w.x>=0.f) continue;
            const auto n=pose*source_[i].normal;
            const auto c=source_[i].color;
            const auto light=glm::vec3(-.39f,.79f,.47f);
            const float lambert=glm::clamp(glm::dot(n,light),0.f,1.f);
            const float sheen=std::pow(glm::clamp(glm::dot(n,glm::normalize(light+glm::vec3(0,0,1))),0.f,1.f),12.f);
            const bool metal=source_[i].material==unsigned(Material::Aluminum);
            const float diffuse=metal ? .67f : .31f;
            tri.colour=glm::sqrt(glm::max(glm::vec3(.006f),c*diffuse*(.33f+lambert)+
                        (metal ? .42f : .042f)*sheen*glm::vec3(1.f,.88f,.76f)));
            triangles_.push_back(tri);
        }
        // Centre in a 2:1 box, leaving breathing space at either end.
        const float radius=std::max({.01f,(hi.x-lo.x)*.5f,hi.y-lo.y});
        for (auto& tri:triangles_)
            for (auto& p:tri.points) p=(p-.5f*(lo+hi))*(.87f/radius);
        std::sort(triangles_.begin(),triangles_.end(),[](const auto& a,const auto& b){return a.depth<b.depth;});
        return triangles_;
    }
};
}

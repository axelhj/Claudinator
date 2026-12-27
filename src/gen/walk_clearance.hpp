#pragma once
#include "gen/road_parts.hpp"
#include <array>

namespace gen::roadparts {

// Clip in 3D so vertical kerbs and their UVs survive at the cut. Only
// travelled strips count. Junction underlays also extend under the walks.
struct WalkClearance {
    struct StripFace {
        std::array<glm::vec2,4> points;
        glm::vec2 lo,hi;
        float low,high;
    };
    std::vector<StripFace> strips;
    static constexpr int side=20;
    std::array<std::vector<std::size_t>,side*side> bins{};
    static int bin(float x) { return std::clamp(int((x+32.f)/16.f),0,side-1); }
    static glm::vec2 flat(glm::vec3 p) { return {p.x,p.z}; }
    void add(glm::vec3 a,glm::vec3 b,glm::vec3 c,glm::vec3 d) {
        StripFace f{{flat(a),flat(b),flat(c),flat(d)},flat(a),flat(a),a.y,a.y};
        for(auto p:{b,c,d}) {
            f.lo=glm::min(f.lo,flat(p)); f.hi=glm::max(f.hi,flat(p));
            f.low=std::min(f.low,p.y); f.high=std::max(f.high,p.y);
        }
        for(int z=bin(f.lo.y);z<=bin(f.hi.y);++z) for(int x=bin(f.lo.x);x<=bin(f.hi.x);++x)
            bins[z*side+x].push_back(strips.size());
        strips.push_back(f);
    }
    using Face=std::vector<Vertex>;
    static bool subtract(const StripFace& s,const Face& original,std::vector<Face>& result) {
        std::array<glm::vec2,4> normals;
        for(int i=0;i<4;++i) {
            const auto v=s.points[(i+1)%4]-s.points[i];
            if(glm::dot(v,v)<1e-8f) return false;
            normals[i]=glm::normalize(glm::vec2(-v.y,v.x));
            if(std::none_of(original.begin(),original.end(),[&](const auto& a) {
                return glm::dot(flat(a.pos)-s.points[i],normals[i])>.0001f;
            })) return false;
        }
        Face face=original;
        auto start=result.size();
        for(int i=0;i<4;++i) {
            Face in,out;
            const auto side=[&](Vertex v) { return glm::dot(flat(v.pos)-s.points[i],normals[i]); };
            auto a=face.back();
            float x=side(a);
            for(const auto& b:face) {
                const float y=side(b);
                if((x<0)!=(y<0)) {
                    Vertex split=a;
                    const float t=x/(x-y);
                    split.pos=glm::mix(a.pos,b.pos,t);
                    split.uv=glm::mix(a.uv,b.uv,t);
                    in.push_back(split); out.push_back(split);
                }
                (y<0?out:in).push_back(b);
                a=b; x=y;
            }
            if(in.size()<3) { result.resize(start); return false; }
            if(out.size()>=3) result.push_back(std::move(out));
            face=std::move(in);
        }
        return true;
    }
    void apply(std::vector<Vertex>& v,std::size_t first) const {
        const auto count=v.size();
        auto write=first;
        std::vector<Face> faces;
        for(auto k=first;k<count;k+=3) {
            const auto mat=Material(v[k].material);
            if(mat==Material::Kerb || mat==Material::Paving) {
                const auto a=v[k].pos,b=v[k+1].pos,c=v[k+2].pos;
                const auto lo=flat(glm::min(a,glm::min(b,c))),hi=flat(glm::max(a,glm::max(b,c)));
                const float top=std::max({a.y,b.y,c.y});
                faces.clear();
                bool changed=false;
                for(int z=bin(lo.y);z<=bin(hi.y) && (!changed || !faces.empty());++z)
                for(int x=bin(lo.x);x<=bin(hi.x) && (!changed || !faces.empty());++x)
                for(auto index:bins[z*side+x]) {
                    const auto& s=strips[index];
                    if(bin(std::max(lo.x,s.lo.x))!=x || bin(std::max(lo.y,s.lo.y))!=z) continue;
                    if(s.low>top+1.f || s.high<top-1.f || s.lo.x>hi.x || s.lo.y>hi.y ||
                       s.hi.x<lo.x || s.hi.y<lo.y) continue;
                    if(faces.empty()) faces.push_back({v[k],v[k+1],v[k+2]});
                    for(auto n=faces.size();n-->0;) {
                        if(!subtract(s,faces[n],faces)) continue;
                        changed=true;
                        if(n+1<faces.size()) faces[n]=std::move(faces.back());
                        faces.pop_back();
                    }
                    if(faces.empty()) break;
                }
                if(changed) {
                    for(const auto& f:faces) for(std::size_t j=2;j<f.size();++j) {
                        const auto n=glm::cross(f[j-1].pos-f[0].pos,f[j].pos-f[0].pos);
                        if(glm::dot(n,n)>1e-12f) v.insert(v.end(),{f[0],f[j-1],f[j]});
                    }
                    continue;
                }
            }
            if(write!=k) for(int j=0;j<3;++j) v[write+j]=v[k+j];
            write+=3;
        }
        if(write!=count) v.erase(v.begin()+write,v.begin()+count);
    }
};
}

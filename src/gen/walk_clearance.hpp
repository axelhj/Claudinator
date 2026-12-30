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
        std::array<float,4> levels{};
        bool cap=false;
    };
    std::vector<StripFace> strips;
    struct RoundEnd {
        std::size_t first, end;
        glm::vec2 centre;
        float radius;
    };
    std::vector<RoundEnd> caps;
    bool cap=false;
    static constexpr int side=20;
    std::array<std::vector<std::size_t>,side*side> bins{};
    static int bin(float x) { return std::clamp(int((x+32.f)/16.f),0,side-1); }
    static glm::vec2 flat(glm::vec3 p) { return {p.x,p.z}; }
    void add(glm::vec3 a,glm::vec3 b,glm::vec3 c,glm::vec3 d) {
        // On very short links the mitred sides can cross. A half-plane
        // clip needs convex faces, so follow the paving's triangle diagonal.
        const auto turn = [](auto x, auto y, auto z) { return glm::cross(z-x,y-x).y; };
        if (turn(a,b,c)>0.f && turn(b,c,d)>0.f && turn(c,d,a)>0.f && turn(d,a,b)>0.f)
            return addConvex(a,b,c,d);
        const auto triangle = [&](auto x, auto y, auto z) {
            const float area = turn(x,y,z);
            if (std::abs(area) < 1.e-6f) return;
            if (area < 0.f) std::swap(y,z);
            addConvex(x,y,z,(x+z)*.5f);
        };
        triangle(a,b,c);
        triangle(a,c,d);
    }
    void addConvex(glm::vec3 a,glm::vec3 b,glm::vec3 c,glm::vec3 d) {
        StripFace f{{flat(a),flat(b),flat(c),flat(d)},flat(a),flat(a),a.y,a.y};
        f.levels={a.y,b.y,c.y,d.y};
        f.cap=cap;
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
                    // A shared edge is traversed in opposite directions.
                    // Symmetric weights and a single rounding to float
                    // give both triangles exactly the same new vertex.
                    const auto t=double(x)/(double(x)-double(y));
                    split.pos=glm::mix(glm::dvec3(a.pos),glm::dvec3(b.pos),t);
                    split.uv=glm::mix(glm::dvec2(a.uv),glm::dvec2(b.uv),t);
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
    // Consecutive cuts along a shared strip seam can leave a one-ULP
    // sliver. Its top is invisible, but extruding a metre-long kerb
    // down from it would put a vertical collision face in a traffic lane.
    static bool sliver(const Face& face) {
        const auto origin=flat(face.front().pos);
        float extent=0.f,area=0.f;
        auto last=glm::vec2(0.f);
        for (const auto& v:face) {
            const auto d=flat(v.pos)-origin;
            extent=std::max(extent,glm::dot(d,d));
            area+=d.x*last.y-d.y*last.x;
            last=d;
        }
        return std::abs(area)<=.000065f*std::sqrt(extent);
    }
    // A clipped top can acquire a new exposed edge beside the asphalt.
    // Seal only finite edges of the cutting strips. Extending their lines
    // through the other pieces would create upright fins inside the paving.
    static void cutKerbs(std::vector<Vertex>& out,const Face& face,const std::vector<const StripFace*>& cuts) {
        MeshBuilder m(out);
        m.surface=kKerb;
        auto a=face.back().pos;
        for (const auto& next:face) {
            const auto b=next.pos;
            const auto d=flat(b-a);
            const float length=glm::length(d);
            if (length>.001f) for (const auto* cut:cuts) {
                bool closed=false;
                for (int j=0;j<4;++j) {
                    const auto p=cut->points[j], edge=cut->points[(j+1)%4]-p;
                    const float size=glm::length(edge);
                    if (size<.001f) continue;
                    const auto n=glm::vec2(-edge.y,edge.x)/size;
                    if (std::abs(glm::dot(flat(a)-p,n))>.0001f || std::abs(glm::dot(flat(b)-p,n))>.0001f) continue;
                    const float t0=glm::dot(p-flat(a),d)/length, t1=t0+glm::dot(edge,d)/length;
                    const float lo=std::max(0.f,std::min(t0,t1)), hi=std::min(length,std::max(t0,t1));
                    if (hi-lo<.001f) continue;
                    const auto u=glm::mix(a,b,lo/length), v=glm::mix(a,b,hi/length), down=glm::vec3(0,kSkirtDepth,0);
                    const auto x=glm::dot(glm::vec2(d.y,-d.x),n)>0.f ? u : v;
                    const auto y=x==u ? v : u;
                    m.quad(x,y,y-down,x-down,{0,0},{hi-lo,0},{hi-lo,1},{0,1});
                    closed=true;
                    break;
                }
                if (closed) break;
            }
            a=b;
        }
    }
    void apply(std::vector<Vertex>& v,std::size_t first,bool onlyBanks=false) const {
        const auto count=v.size();
        auto write=first;
        std::vector<Face> faces;
        std::vector<const StripFace*> cuts;
        for(auto k=first;k<count;k+=3) {
            const auto mat=Material(v[k].material);
            // This range contains only the road mesh. Its ground triangles
            // are embankments, whose toes can extend beyond a junction mouth.
            if(mat==Material::Ground || (!onlyBanks && (mat==Material::Kerb || mat==Material::Paving))) {
                const auto a=v[k].pos,b=v[k+1].pos,c=v[k+2].pos;
                const auto lo=flat(glm::min(a,glm::min(b,c))),hi=flat(glm::max(a,glm::max(b,c)));
                const float top=std::max({a.y,b.y,c.y});
                // A long sloped bank may span more than a metre at the
                // middle LOD. Test its whole interval against stair aprons.
                const float bottom=onlyBanks ? std::min({a.y,b.y,c.y}) : top;
                faces.clear();
                cuts.clear();
                bool changed=false;
                for(int z=bin(lo.y);z<=bin(hi.y) && (!changed || !faces.empty());++z)
                for(int x=bin(lo.x);x<=bin(hi.x) && (!changed || !faces.empty());++x)
                for(auto index:bins[z*side+x]) {
                    const auto& s=strips[index];
                    if(bin(std::max(lo.x,s.lo.x))!=x || bin(std::max(lo.y,s.lo.y))!=z) continue;
                    if(s.low>top+1.f || s.high<bottom-1.f || s.lo.x>hi.x || s.lo.y>hi.y ||
                       s.hi.x<lo.x || s.hi.y<lo.y) continue;
                    if(faces.empty()) faces.push_back({v[k],v[k+1],v[k+2]});
                    for(auto n=faces.size();n-->0;) {
                        if(!subtract(s,faces[n],faces)) continue;
                        changed=true;
                        if (mat==Material::Paving && (cuts.empty() || cuts.back()!=&s)) cuts.push_back(&s);
                        if(n+1<faces.size()) faces[n]=std::move(faces.back());
                        faces.pop_back();
                    }
                    if(faces.empty()) break;
                }
                if(changed) {
                    if (!cuts.empty()) {
                        std::erase_if(faces,sliver);
                        for (const auto& f:faces) cutKerbs(v,f,cuts);
                    }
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

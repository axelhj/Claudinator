#include "gen/plants.hpp"

#include "gen/bush.hpp"
#include "gen/burnt_wood.hpp"
#include "gen/cactus.hpp"
#include "gen/props.hpp"
#include "gen/car.hpp"
#include "gen/plant_parts.hpp"
#include "gen/square.hpp"
#include "gen/tree.hpp"
#include "gen/tree_species.hpp"
#include "gen/vegetation.hpp"
#include "gen/woodland_mesh.hpp"
#include <bit>

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>
#include <stdexcept>

namespace gen {
namespace {

glm::ivec2 chunkOf(glm::vec3 p, Model model) {
    const bool close=model==Model::GrassA || model==Model::GrassB || groundDetail(model);
    const double side=close ? 8. : kPlantChunk;
    return {int(std::floor(p.x / side)), int(std::floor(p.z / side))};
}

std::vector<Vertex> billboard(Model m, int lod, TreeLook look) {
    const auto source = plantMesh(m, 0, look);
    const ImpostorFrame f = impostorFrame(source);
    const float r = f.radius, b = f.bottom, t = f.top, y = b + kImpostorTopAt * (t - b);
    std::vector<Vertex> v;
    const auto quad = [&](const std::array<glm::vec3, 4>& q, glm::vec3 n, std::uint32_t layer) {
        const plant::Brush brush{Material::Impostor, glm::vec3(1.0f), layer};
        const glm::vec2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int i : {0, 1, 2, 0, 2, 3}) plant::vertex(v, q[std::size_t(i)], n, uv[i], brush);
    };
    const std::uint32_t side = 2u * std::uint32_t(m);
    if (lod == 2) {
        float mid = 1.f, slope = 0.f;
        for (int i=-12;i<=12;++i) {
            float gradient = .10f*i, required = .10f + .5f*std::abs(gradient);
            for (const auto& x : source) {
                float u = (x.pos.y-b)/(t-b);
                float d = glm::length(glm::vec2(x.pos.x,x.pos.z))/r;
                required = std::max(required,d+.012f-gradient*(u-.5f));
                if (required>=mid) break;
            }
            if (required<mid) { mid=required; slope=gradient; }
        }
        const plant::Brush brush{Material::Impostor,glm::vec3(1),side};
        for (int i : {0,1,2,0,2,3}) {
            float w = mid+(i>=2 ? .5f : -.5f)*slope;
            float x = i==1 || i==2 ? w : -w;
            plant::vertex(v,{x*r,i>=2 ? t : b,0},{0,0,1},{.5f+.5f*x,float(i>=2)},brush);
        }
    } else quad({{{-r,b,0},{r,b,0},{r,t,0},{-r,t,0}}},{0,0,1},side);
    // A palm grows along a quadratic centreline. Carry its attachment point
    // in the otherwise white side vertices so two views can align the stem.
    if (m>=Model::PalmA && m<=Model::PalmC) {
        const auto first=std::find_if(source.begin(),source.end(),[](const auto& x){
            return x.material==std::uint32_t(Material::Leaves) && x.uv==glm::vec2(0,.5f);
        });
        if (first==source.end()) throw std::logic_error("Missing palm frond attachment");
        const auto boot=first->pos;
        for (auto& x:v) x.color={.5f+boot.x/(2*r),.5f+boot.z/(2*r),(boot.y-b)/(t-b)};
    }
    quad({{{-r, y, r}, {r, y, r}, {r, y, -r}, {-r, y, -r}}}, {0, 1, 0}, side + 1u);
    return v;
}

}              

struct TreeDimensions {
    float radius = 0.f, reach = 0.f, height = 0.f;
};

static TreeDimensions dimensions(Model model) {
    static const auto trees = [] {
        std::array<TreeDimensions, kFirstBush> out{};
        for (int i = 0; i < kFirstBush; ++i) {
            const auto mesh = plantMesh(Model(i), 0);
            const auto bounds = impostorFrame(mesh);
            auto& d = out[std::size_t(i)];
            d.radius = bounds.radius;
            d.height = bounds.top;
            for (const auto& v : mesh) d.reach = std::max(d.reach, glm::length(glm::vec2(v.pos.x, v.pos.z)));
        }
        return out;
    }();
    return int(model) < kFirstBush ? trees[std::size_t(model)] : TreeDimensions{};
}

float crownReach(Model m) { return dimensions(m).reach; }
float crownRadius(Model m) { return dimensions(m).radius; }
float matureScale(Model m, float metres) { return metres / std::max(dimensions(m).height, 1.f); }

ImpostorFrame impostorFrame(const std::vector<Vertex>& lod0) {
    ImpostorFrame f{0.0f, 1e9f, -1e9f};
    for (const Vertex& v : lod0) {
        f.radius = std::max(f.radius, glm::length(glm::vec2(v.pos.x,v.pos.z)));
        f.bottom = std::min(f.bottom, v.pos.y);
        f.top = std::max(f.top, v.pos.y);
    }
    return f;
}

std::vector<Vertex> treeFinish(std::vector<Vertex> mesh, Model model) {
    const bool oak = model == Model::LiveOakA || model == Model::LiveOakB;
    for (auto& v : mesh) {
        if (oak) { v.pos.x *= .5f; v.pos.z *= .5f; v.normal = glm::normalize(v.normal * glm::vec3(2, 1, 2)); }
        if (model==Model::Ficus && v.material==std::uint32_t(Material::Leaves) && !v.windowId)
            v.windowId=0x46494300u;
        if (v.material == std::uint32_t(Material::Bark))
            v.windowId = pine(model) ? 1u : model >= Model::PalmA && model <= Model::PalmC ? 2u : 0u;
    }
    return mesh;
}
std::vector<Vertex> treeMesh(Model m,TreeLook look,TreeLayers layers) {
    for (auto v:{layers.close,layers.inside}) if (v) v->clear();
    auto finish = [&](std::vector<Vertex> mesh) {
        for (auto v:{layers.close,layers.inside}) if (v) *v=treeFinish(std::move(*v),m);
        return treeFinish(std::move(mesh),m);
    };
    if (m>=Model::SilverBirch && m<=Model::Cypress) return finish(species::build(m,look,layers));
    switch (m) {
        case Model::BroadleafA: return finish(broadleafTree(11,false,look,layers));
        case Model::BroadleafB: return finish(broadleafTree(12,false,look,layers));
        case Model::BroadleafC: return finish(broadleafTree(13,false,look,layers));
        case Model::LiveOakA: return finish(liveOak(21,look,layers));
        case Model::LiveOakB: return finish(liveOak(22,look,layers));
        case Model::PalmA: return finish(palmTree(31,look,layers));
        case Model::PalmB: return finish(palmTree(32,look,layers));
        case Model::PalmC: return finish(palmTree(33,look,layers));
        case Model::PineA: return finish(pineTree(41,false,look,layers));
        case Model::PineB: return finish(pineTree(42,false,look,layers));
        case Model::PineC: return finish(pineTree(43,false,look,layers));
        case Model::GrandHardwood: return finish(broadleafTree(61,true,look,layers));
        case Model::GrandPine: return finish(pineTree(62,true,look,layers));
        case Model::Ficus: return finish(rubberTree(look,layers));
        default: return {};
    }
}

std::vector<Vertex> plantMesh(Model m, int lod, TreeLook look, std::vector<Vertex>* close) {
    if (close) close->clear();
    if (hasImpostor(m) && lod > 0) return billboard(m,lod,look);
    if (lod == 2) return {};
    if (m==Model::BurntSnag) {
        std::vector<Vertex> out;
        MeshBuilder b(out);
        cinders::snag(b,cinders::kPrototype,-1.,lod);
        return out;
    }
    if (isCar(m) || m==Model::FreightTrailer) return carMesh(m, lod);
    if (cactus(m)) return cactusMesh(m,lod);
    if (groundDetail(m)) return lod ? std::vector<Vertex>{} : woodland::mesh(m);
    if (m >= Model::Mailbox) return propMesh(m,lod);
    if (m == Model::Bench) {              
        std::vector<Vertex> out;
        MeshBuilder b(out);
        bench(b, glm::vec3(0.0f), {0.0f, 1.0f}, lod);
        return out;
    }
    if (hasImpostor(m)) return treeMesh(m,look,{close});
    switch (m) {
        case Model::BushA: return roundBush(51, lod);
        case Model::BushB: return roundBush(52, lod);
        case Model::BushC: return roundBush(53, lod);
        case Model::AzaleaA: return azalea(61, lod);
        case Model::AzaleaB: return azalea(64, lod);
        case Model::PalmettoA: return palmetto(71, lod);
        case Model::PalmettoB: return palmetto(72, lod);
        case Model::GrassA: return grassTuft(81, lod);
        case Model::GrassB: return grassTuft(82, lod);
        case Model::Reeds: return reedClump(85, lod);
        case Model::CropStalks: return cropStalks(83, lod);
        case Model::CropHead: return cropHead(84, lod);
        default: return {};
    }
}

bool castsShadow(Model m) { return !isGrass(m); }

Instances packPlants(std::vector<Plant> plants) {
    const auto key = [](const Plant& p) {
        const glm::ivec2 c = chunkOf(p.pos, p.model);
        return std::tuple(int(p.model), c.y, c.x, p.pos.z, p.pos.x);
    };
    std::sort(plants.begin(), plants.end(),
              [&](const Plant& a, const Plant& b) { return key(a) < key(b); });
    Instances out;
    out.data.reserve(plants.size());
    for (const Plant& p : plants) {
        const glm::ivec2 c = chunkOf(p.pos, p.model);
        InstanceGroup* g = out.groups.empty() ? nullptr : &out.groups.back();
        // Bikes are rare and can share a showroom. Keep their ranges
        // independent so approaching one never upgrades the entire row.
        if (!g || g->model != p.model || isBike(p.model) || chunkOf(out.data[g->first].pos, p.model) != c) {
            out.groups.push_back({p.model, std::uint32_t(out.data.size()), 0, p.pos, p.pos, 0.0f});
            g = &out.groups.back();
        }
        ++g->count;
        g->lo = glm::min(g->lo, p.pos);
        g->hi = glm::max(g->hi, p.pos);
        g->maxScale = isCar(p.model) ? 1.f : std::max(g->maxScale, p.scale);
        auto tint=p.tint;
        if (p.model == Model::GrassA || p.model == Model::GrassB) {
            g->maxScale = std::max(1.f, g->maxScale);
            // Grass already needs scale and yaw. Preserve both, using the
            // lowest mantissa bits of the two 32-bit colour channels. The
            // change in tint stays under 1/4096. See grass_grade.glsl.
            const auto carry=[](float channel,ParkAngle grade) {
                const auto slope=std::uint32_t(std::clamp(int(grade.steps)+1024,0,2047));
                return std::bit_cast<float>((std::bit_cast<std::uint32_t>(channel)&~2047u)|slope);
            };
            tint.r=carry(tint.r,p.pitch);
            tint.b=carry(tint.b,p.roll);
        }
        out.data.push_back({p.pos, p.yaw, tint, isCar(p.model) ? p.packedTilt() : p.scale});
    }
    return out;
}

}                  

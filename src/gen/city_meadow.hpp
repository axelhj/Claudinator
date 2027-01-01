#pragma once

#include "gen/fence.hpp"
#include "gen/plants.hpp"
#include "grid.hpp"
#include "plots.hpp"

#include <optional>
#include <vector>

namespace town { class Plan; }

namespace gen {
struct TerrainSurface;

namespace greenway {

using Point=glm::dvec2;
inline constexpr double half=1.96,joint=2.91,sidewalkWidth=1.8;

struct Walk {
    Point from,to;
    std::uint64_t id;
    bool sidewalk=false;
};

struct Footbridge {
    Point centre,axis;
    double span,reach,deck,left,right,leftPier,rightPier;
    bool rail;
    bool contains(Point p,double margin=0.) const;
    void mesh(std::vector<Vertex>& out,Point origin,int lod,bool collision) const;
};

struct Park {
    Point origin;
    std::vector<Walk> paths;
    std::optional<town::Plot> parking{};

    double apron=0.;
    std::optional<Footbridge> bridge{};

    bool driveway(Point point,double margin=0.) const;
    bool paved(Point point,double margin=0.) const;
    void clear(std::vector<Plant>& plants) const;
    void mesh(std::vector<Vertex>& out,const TerrainSurface&,int lod) const;
    void borders(MeshBuilder& m,const town::Plan&,int lod,std::vector<FencePanel>* panels,
                 const fire::Cell* damage=nullptr) const;
};

// World coordinates identify each node independently of the visible cell.
// Pass a plant sink only when producing the visible or physical tree set.
Park survey(const town::Plan&,grid::CellCoord cell,std::vector<Plant>* plants=nullptr,int lod=0);

} // namespace greenway
} // namespace gen

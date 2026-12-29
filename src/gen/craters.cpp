#include "gen/terrain_mesh.hpp"

#include "plan.hpp"

namespace gen {

void addCellTerrain(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
                    const CityGround* city, TerrainSurface& surface, const fire::Cell*) {
    addTerrain(out,plan.island(),cell,lod,city,&surface);
}

}

#include "gen/vegetation.hpp"

namespace gen {

Instances plantCell(const town::Plan&, grid::CellCoord, int lod) {
    if (lod >= kPlantLods) return {};
    return packPlants({});
}

}  // namespace gen

#pragma once

#include "../esplanade.hpp"
#include "gen/fence.hpp"
#include "gen/plants.hpp"
#include "plan.hpp"

namespace gen {
struct PlantSite;
namespace roadparts {
struct Ctx;
class StreetSurface;
}
namespace avenue {

using town::esplanade::Block;
void section(roadparts::Ctx& c,const Block& block,double t0,double t1,
             const std::vector<double>& offsets,const std::vector<double>& a,const std::vector<double>& b);
void park(std::vector<Plant>& cars,const town::Plan& plan,grid::CellCoord cell,
          const town::Road& road,const roadparts::StreetSurface& surface);
void plant(PlantSite& site,const town::RoadView& view);
void hedges(MeshBuilder& m,const town::Plan& plan,const town::RoadView& view,
            grid::CellCoord cell,int lod,std::vector<FencePanel>* panels,const fire::Cell* damage);
}
}

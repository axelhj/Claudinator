                                                                                           
                                                                                                
                                                                                               
                                                                                              
                                                                                             
                                      
#pragma once

#include "grid.hpp"
#include "esplanade.hpp"
#include "plan.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace traffic {

struct Lane {
    std::vector<glm::dvec2> pts;
    std::vector<double> at;                             
    std::vector<int> next;                                                                          
    int node = -1;                                                                              
    bool link = false;
    bool crossing = false;                                   
    float roadSide = 0.0f;                                                        
    float speed = 10.0f;           
    double halfWidth = 4.5;                                                             
    int road = -1;
    bool motorway = false;
    float deckHeight = 0.f;

    double length() const { return at.empty() ? 0.0 : at.back(); }
    glm::dvec2 point(double s) const;
    glm::dvec2 dir(double s) const;         
};

struct Node {
    glm::dvec2 pos{0.0};
    int degree = 0;                               
    double radius = 0.0;                                 
};

struct Lanes {
    std::vector<Lane> lanes;
    std::vector<Node> nodes;
    std::vector<int> promenades;
    std::vector<int> waterfront;
    std::vector<town::esplanade::Strip> medians;
    bool acrossMedian(glm::dvec2 from,glm::dvec2 to) const;
    std::unordered_map<std::uint64_t, std::vector<int>> byCell;                            
    std::unordered_map<std::uint64_t, int> cars;                                             
    const town::Plan* plan = nullptr;                                                        

                                                                                             
                      
    std::optional<double> height(int lane, glm::dvec2 p) const;

                                                                                             
                                                           
    int nearest(glm::dvec2 p, glm::dvec2 heading, double maxDist, double& s) const;
                                                                               
    int carsAt(grid::CellCoord c) const {
        const auto it = cars.find(grid::key(c));
        return it == cars.end() ? -1 : it->second;
    }
};

                                                                                         
                                                                   
int trafficAt(const town::Plan& plan, glm::dvec2 p);

                                                                      
double laneOffset(const town::Road& road);
                                                                                       
                                                                             
struct GraphRoads {
    GraphRoads(const town::Plan& plan, const town::RoadView* view);
    const std::vector<town::Road>& roads() const { return view_ ? local_ : base_; }
    int baseIndex(std::size_t road) const;
private:
    const std::vector<town::Road>& base_;
    bool view_;
    std::vector<town::Road> local_;
    std::vector<int> original_;
};

Lanes buildLanes(const town::Plan& plan, const town::RoadView* view = nullptr);

                                                          
                                                            
struct Stretch {
    std::size_t road, i0, i1;
    int n0, n1;
};
                                                            
void stretches(const std::vector<town::Road>& roads, std::vector<Node>& nodes, std::vector<Stretch>& out);
void measure(Lane& l);
                                                                                      
std::vector<glm::dvec2> offsetLine(const std::vector<glm::dvec2>& p, double d);
std::vector<glm::dvec2> trimLine(const std::vector<glm::dvec2>& p, double from, double to);

}                      

                                                                                       
                                                                                           
                                                                                            
                                                                                            
                                                                                              
                                                                                 
                                                                                       
                                                                                                
                                                                              
                                                                                            
                                                                                       
                                                                                              
                                                                            
#pragma once

#include "airfields.hpp"
#include "harbour.hpp"
#include "neighbourhood.hpp"
#include "terrain.hpp"
#include "towns.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <memory>
#include <vector>

namespace town {

                                                                                          
                    
enum class RoadKind : std::uint8_t { Ring, Arterial, Collector, Street, Highway };
inline constexpr double kRingWidth = 13.0, kArterialWidth = 10.0;
                                                                                          
                                                   
inline constexpr double kHighwayWidth = 24.0;
inline constexpr double kHighwayLanes[2] = {3.25, 6.75};                                
inline constexpr double kPlazaClear = 75.0;                                            
inline constexpr double kParkingWidth = 8.0;                                                               

struct LazyGrade;
struct RoadProfile {
    std::vector<float> grade;
    std::vector<glm::dvec2> pins;
    double baseHeight(double s) const;
};

struct Road {
    RoadKind kind = RoadKind::Arterial;
    double width = kArterialWidth;                
    double sidewalk = 0.0;                      
    int hood = -1;                                                                  
    bool deadEnd = false;                                                             
    std::vector<glm::dvec2> pts;
                                                                                              
                                                                                     
    int layer = 0;
    int town = 0;                                                                      
                                                                                              
                               
    std::shared_ptr<LazyGrade> grade{};
    const RoadProfile& profile() const;
    bool continental = false;                                                    
    bool dirt = false;
    bool intercity = false;
    bool slip = false; // Points run in the permitted direction of travel.
    bool crosstown = false; // Urban relief route, capable of terminating at arterial intersections.
    bool highwayRoute() const { return kind == RoadKind::Highway || intercity; }
    double gradeAt(double s) const;                  
                                                                
    double halfCorridor() const { return width * 0.5 + sidewalk; }
};

                                                                                              
                                                                                           
inline constexpr double kRampLength = 145.0;                                                 
inline constexpr double kClearance = 6.0;                                       
inline constexpr double kDeckDepth = 1.4;                                                       
inline constexpr double kOpenHeight = 4.0;                                                    
inline constexpr double kPierSpacing = 30.0;
inline constexpr double kPierColumns[3] = {-7.0, 0.0, 7.0};                                   
inline constexpr double kColumnRadius = 0.6;
                                                                                              
                                                                                            
                                    
inline constexpr double kBridgeRamp = 700.0, kBridgeClear = 40.0, kBridgePier = 60.0;
inline constexpr double kMainSpan = 560.0, kPylonHeight = 110.0;
struct Viaduct {
    std::size_t road = 0;
    double ramp = kRampLength;                       
    bool bridge = false;                                                                          
    bool crossing = false;
    bool localSpan() const { return crossing || river; }
    bool river = false;                                                                      
    std::vector<double> pylons;
    double s0 = 0.0, s1 = 0.0;                    
    double h0 = 0.0, h1 = 0.0;                                          
    double rise = 0.0;                                                             
                                                                                              
                             
    double a0 = 0.0, a1 = 0.0;
    std::vector<double> piers;                                                        
    std::vector<double> junctions;                                                            
    std::vector<double> under;                                       
                                                              
    double ease(double s) const;
                                                                                           
    double top(double s, double ground) const;
    bool over(double s) const { return s > s0 && s < s1; }
                                                
    bool clearUnder(double s) const { return s >= s0 + ramp && s <= s1 - ramp; }
};

                                                                                              
                                                                                          
                                                                                               
struct SquareSite {
    int hood = -1;
    glm::dvec2 centre{0.0}, front{0.0, 1.0}, size{40.0};
    glm::dvec2 civic{0.0}, civicSize{36.0, 30.0};                                                 
};

inline constexpr double kLayerLift = 0.0015;                                                           
inline constexpr int kMaxLayer = 7;

struct RoadNet {
    std::vector<Road> roads;                         
    std::vector<Viaduct> viaducts;                                              
    std::vector<SquareSite> squares;                                                               
    struct Box {
        glm::dvec2 lo{1e18}, hi{-1e18};
        bool empty() const { return lo.x > hi.x; }
    };
    std::vector<Box> towns;                                                  
    std::vector<Box> bounds;                                                        
                                                                     
    bool near(std::size_t i, glm::dvec2 p, double d) const {
        return i >= bounds.size() || (p.x >= bounds[i].lo.x - d && p.x <= bounds[i].hi.x + d && p.y >= bounds[i].lo.y - d && p.y <= bounds[i].hi.y + d);
    }
    glm::dvec2 lo{0.0}, hi{0.0};                               
};

                                                                                              
                                                                                             
                                                         
                                                                                            
                                                                                                                       
inline constexpr double kGradeStep = 4.0;
terrain::Cut roadCuts(const RoadNet& net, const terrain::Island& island);
void gradeRoads(RoadNet& net, const terrain::Island& island, bool onlyExisting = false);
void addInterchanges(RoadNet& net, const terrain::Island& land);
void addRiverBridges(RoadNet& net, const terrain::Island& island);
void settleDeadEnds(RoadNet& net);
                                                                            
double roadHeight(const terrain::Island& island, glm::dvec2 p);
                                                     
double arcLength(const Road& r, glm::dvec2 p);
                                                                                                     
double surfaceHeight(const terrain::Island& island, const RoadNet& net, int road, glm::dvec2 p);

                                                                                            
                                                            
                                                                                               
                                                       
RoadNet buildRoads(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                   const std::vector<Town>& towns = {}, const std::vector<Airfield>& airfields = {},
                   std::vector<Harbour>* harbours = nullptr);

                                                                                                  
                                                                                               
                                                                                             
void linkDowntown(RoadNet& net, const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                  const std::vector<std::vector<glm::dvec2>>& verts);
                                                                                              
                                                                            
inline constexpr double kRingArterialReach = 1500.0;
void ringArterials(RoadNet& net, const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                   const std::vector<std::vector<glm::dvec2>>& verts, const std::vector<bool>& linked);
                                                                                               
                                                                                            
                                                                                                                                         
                                                                   
void pickHighway(RoadNet& net, const terrain::Island& island);
                                                                                              
                                                                                              
                                
void finishHighway(RoadNet& net);
                                                                                             
                                                                       
void bridgeStrait(RoadNet& net, const terrain::Island& island, const std::vector<Town>& towns);
                                                                                          
                                                                                            
void nodeCrossings(RoadNet& net, bool startsWithRing = true);
bool linkIsolatedTowns(RoadNet& net, const terrain::Island& land, const std::vector<Town>& towns,
                       const std::vector<Airfield>& airfields);
                                                                                           
                                                                               
void linkAirfields(RoadNet& net, const terrain::Island& land, const std::vector<Airfield>& airfields);
                                                                                               
                                                                         
std::vector<Road> buildStreets(const terrain::Island& island, const std::vector<Neighbourhood>& hoods, int hood,
                               std::optional<SquareSite>& square, std::uint64_t layoutSalt = 0);

struct Segment {
    glm::dvec2 a, b;
    double width;
    RoadKind kind;
};
std::vector<Segment> segments(const RoadNet& net);
                                                                                      
double distanceToMainRoad(const RoadNet& net, glm::dvec2 p);

                                                          
inline bool cropLine(glm::dvec2& a, glm::dvec2& b, glm::dvec2 lo, glm::dvec2 hi) {
    const glm::dvec2 d = b - a;
    double begin = 0.0, end = 1.0;
    for (int axis = 0; axis < 2; ++axis) {
        if (std::abs(d[axis]) < 1e-8) {
            if (a[axis] < lo[axis] || a[axis] >= hi[axis]) return false;
            continue;
        }
        double t0 = (lo[axis] - a[axis]) / d[axis], t1 = (hi[axis] - a[axis]) / d[axis];
        if (t0 > t1) std::swap(t0, t1);
        begin = std::max(begin, t0);
        end = std::min(end, t1);
    }
    if (end - begin < 1e-7) return false;
    b = glm::clamp(a + end * d, lo, hi);
    a = glm::clamp(a + begin * d, lo, hi);
    return true;
}

                                                                                                
inline std::optional<glm::dvec2> segmentCross(glm::dvec2 p, glm::dvec2 q, glm::dvec2 a, glm::dvec2 b) {
    const glm::dvec2 r = q - p, s = b - a;
    const double den = r.x * s.y - r.y * s.x;
    if (std::abs(den) < 1e-9) return std::nullopt;
    const glm::dvec2 ap = a - p;
    const double t = (ap.x * s.y - ap.y * s.x) / den, u = (ap.x * r.y - ap.y * r.x) / den;
    if (t < 0.0 || t > 1.0 || u < 0.0 || u > 1.0) return std::nullopt;
    return glm::dvec2(t, u);
}

                                     
inline glm::dvec2 closestOnSegment(glm::dvec2 p, glm::dvec2 a, glm::dvec2 b) {
    const glm::dvec2 ab = b - a;
    const double t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-12), 0.0, 1.0);
    return a + ab * t;
}
inline double segmentDistance(glm::dvec2 p, glm::dvec2 a, glm::dvec2 b) {
    return glm::length(p - closestOnSegment(p, a, b));
}

}                   

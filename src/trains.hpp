                                                                                            
                                                                                           
                                                                                        
                                                                                             
                                                                                              
                                                                               
                                                                                             
                                                               
                                                                                              
                                           
#pragma once

#include "local_rail.hpp"
#include "vehicle_draw.hpp"

#include <glm/glm.hpp>

#include <optional>
#include <utility>
#include <vector>

class Trains {
public:
    static constexpr double kTop = 83.0;                       
    static constexpr double kAccel = 0.5, kBrake = 0.7, kLateral = 0.9;         
    static constexpr double kDwell = 15.0, kHeadway = 60.0;                  
    static constexpr double kLength = gen::kTrainCars * (gen::kCarLength + gen::kCarGap) - gen::kCarGap;
    static constexpr float kRailTop = 0.16f;                             

    struct Train {
        int dir = 1;                                                   
        double head = 0.0;                     
        double speed = 0.0;         
        int stopped = -1;
        int line = -1;
        bool through=false;
        int cars() const { return line<0 ? gen::kTrainCars : 2; }
        double length() const { return cars()*(gen::kCarLength+gen::kCarGap)-gen::kCarGap; }
    };
    struct Pose {
        glm::dvec3 pos{0.0};                                            
        glm::mat3 rot{1.0f};                                                 
    };

    // A route may be longer than the active planning window. Keep a
    // chart-space fix rather than vector indices that change on a reload.
    struct Rider {
        glm::dvec2 centre{},forward{};
        bool local=false,limited=false;
    };
    Rider rider(int train) const;
    int resume(const Rider&,double time);

    explicit Trains(const town::Railway& rail,const town::LocalRail* local=nullptr);
    void update(double time);                                         
    const std::vector<Train>& trains() const { return trains_; }
    int perDirection(int dir) const { return count_[dir > 0 ? 0 : 1]; }
    double period(int dir) const { return table_[dir > 0 ? 0 : 1].period; }
    Pose car(const Train& t, int c) const;                           
    void draws(glm::dvec3 near, double reach, std::vector<TrainDraw>& out, int cockpit = -1) const;
                                                                                            
                                                   
    std::optional<std::pair<int, glm::vec3>> doorNear(glm::vec3 feet, float reach) const;
    glm::vec3 door(int train) const;                                                      
                                                                              
    std::optional<glm::vec3> hit(glm::vec3 p, float margin) const;

private:
    struct Passage {
        double begin,end,s,entry,exit,minimum;
    };
    struct Timetable {
        std::vector<std::size_t> point;                                                           
        std::vector<double> v, arrive, leave;
        std::vector<int> station;                                                          
        double period = 0.0;
        double phase = 0.0;
        int count = 0;
        const town::Railway* rail=nullptr;
        const town::LocalLine* regional=nullptr;
        std::vector<Passage> bypass;
    };
    void build(Timetable& tt, const town::Railway& rail, int dir,bool local);
    double arcOf(const Timetable& tt, int dir, double tau, double& speed, int& stopped) const;
    static void passingPaths(Timetable& tt);
    double localArc(const Timetable& tt,Train& t,double phase,bool limited) const;
    glm::dvec3 trackAt(double s,const Train& t) const;
    const town::Railway& route(const Train& t) const { return t.line<0 ? rail_ : *local_[t.line].rail; }
    float platformSide(const Train& t,const Pose& car) const;
    std::vector<Timetable> local_;

    const town::Railway& rail_;
    Timetable table_[2];
    int count_[2] = {0, 0};
    std::vector<Train> trains_;
};

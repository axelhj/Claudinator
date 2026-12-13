                                                                                            
                                                                                           
                                                                                               
                                                                                           
#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <optional>
#include <vector>

namespace missions {

inline constexpr int kSeries = 5, kPerSeries = 15, kMissions = kSeries * kPerSeries;
enum class Series : std::uint8_t { Red, Green, Blue, Purple, Taxi };
glm::vec3 seriesColour(Series s);

enum class Kind : std::uint8_t { Checkpoints, Delivery, Fare };
                                                                                          
                                                      
enum class Condition : std::uint8_t { None, KeepCar, Chaser };

struct Mission {
    int id = 0;                                                 
    Series series = Series::Red;
    Kind kind = Kind::Checkpoints;
    Condition condition = Condition::None;
    glm::dvec2 start{0.0};                                               
    glm::dvec2 facing{0.0, 1.0};                                                     
    std::vector<glm::dvec2> points;                                                                  
    float time = 0.0f;                                                               
};

inline constexpr float kReach = 6.0f;                                       
inline constexpr float kOutOfTaxi = 5.0f;                                           

enum class State : std::uint8_t { Waiting, Active, Passed, Failed };
enum class Fail : std::uint8_t { None, Time, Wrecked, Caught, LeftTaxi, Quit, BlewUp, Died };

                                        
struct Status {
    glm::dvec2 at{0.0};                                            
    bool wrecked = false;                                                  
    bool caught = false;                                   
    bool taxi = false;                          
    bool driving = false;                                                                       
};

class Run {
public:
    explicit Run(const Mission& m) : m_(m) {}

    void accept();                      
    void quit() { fail(Fail::Quit); }                     
    void fail(Fail f);                                        
    void update(const Status& s, float dt);

    const Mission& mission() const { return m_; }
    State state() const { return state_; }
    Fail fail() const { return fail_; }
    int next() const { return next_; }                           
                                                                                      
    bool carrying() const { return m_.kind != Kind::Checkpoints && next_ > 0; }
    float timeLeft() const { return left_; }                               
                                     
    std::optional<glm::dvec2> target() const;

private:
    void failWith(Fail f);

    Mission m_;
    State state_ = State::Waiting;
    Fail fail_ = Fail::None;
    int next_ = 0;
    float left_ = 0.0f, outOfTaxi_ = 0.0f;
};

}                       

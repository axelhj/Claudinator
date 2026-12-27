                                                                                              
                                          
                                                                                            
                  
                                                                                       
                                                                                              
                   
                                                                                        
                                                                                            
                                                            
#pragma once

#include "audio/effects.hpp"
#include "plan.hpp"

#include <glm/glm.hpp>

namespace audio {

struct AmbienceLevels {
    float wind = 0.0f, surf = 0.0f, birds = 0.0f, hum = 0.0f;              
};
AmbienceLevels ambienceLevels(const town::Plan& plan, glm::vec3 listener);

                                                           
class Ambient : public Source {
public:
    void set(float level) { target_ = level; }

protected:
    explicit Ambient(std::uint64_t seed) : noise_(seed) {}
    float level() {               
        level_ += (target_ - level_) * 0.00005f;
        return level_;
    }
    float noise() { return noise_.uniform(-1.0f, 1.0f); }
    Rng noise_;

private:
    float target_ = 0.0f, level_ = 0.0f;
};

class Wind : public Ambient {
public:
    explicit Wind(std::uint64_t seed) : Ambient(rng::hash(seed, 0x3170)) {}
    void render(float* out, int n) override;

private:
    float gust_ = 0.5f, gustTarget_ = 0.5f;
    int untilGust_ = 0;
    LowPass a_, b_;
};

class Rain : public Ambient {
public:
    explicit Rain(std::uint64_t seed) : Ambient(rng::hash(seed, 0x5241494e)) {}
    void render(float* out, int n) override;

private:
    LowPass mist_, bed_, patter_;
    float drop_ = 0.f, decay_ = 0.f, pitch_ = 0.f;
    int nextDrop_ = 0;
};

class Surf : public Ambient {
public:
    explicit Surf(std::uint64_t seed) : Ambient(rng::hash(seed, 0x5F2F)) {}
    void render(float* out, int n) override;

private:
    double t_ = 0.0, next_ = 0.0, wave_ = -100.0;                                      
    float size_ = 1.0f;
    LowPass a_, b_;
};

class Birds : public Ambient {
public:
    explicit Birds(std::uint64_t seed) : Ambient(rng::hash(seed, 0xB12D)) { chirps_.reserve(8); }
    void setNight(bool night);
    void render(float* out, int n) override;

private:
    struct Chirp {
        double at;
        float length, from, to, trill;
    };
    void song(double from);
    void nightCall();
    bool night_ = false;
    float last_ = 0.f, tail_ = 0.f;
    double t_ = 0.0, next_ = 0.5;
    std::vector<Chirp> chirps_;
    double phase_ = 0.0;
};

class Hum : public Ambient {
public:
    explicit Hum(std::uint64_t seed) : Ambient(rng::hash(seed, 0x4A11)) {}
    void render(float* out, int n) override;

private:
    double t_ = 0.0;
    float brown_ = 0.0f;
    LowPass a_;
};

}                    

                                                                                              
                                                                                            
                                                                                               
                                                                                            
#pragma once

#include "audio/source.hpp"
#include "rng.hpp"

#include <cstdint>
#include <vector>

namespace audio {

class Babble : public Source {
public:
    Babble(std::uint64_t seed, float pitch);                                          

                                      
    void render(float* out, int n) override;
                                                                         
    float openness(double t);
    float pitch() const { return pitch_; }

private:
    struct Syllable {
        double start = 0.0, length = 0.0;
        int vowel = 0;
        bool voiced = false;                                      
        bool consonant = false;                                   
        float tone = 1.0f;                                   
    };
    const Syllable& at(double t);                                   
    float envelope(const Syllable& s, double t) const;

    std::uint64_t seed_;
    float pitch_;
    std::vector<Syllable> schedule_;
                   
    std::int64_t sample_ = 0;
    double phase_ = 0.0;
    float f0_ = 0.0f;                                        
    float y1_[2] = {}, y2_[2] = {};                       
    float f1_ = 700.0f, f2_ = 1200.0f;                      
    Rng noise_;
};

}                    

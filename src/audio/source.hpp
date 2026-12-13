                                                                                      
                                                                            
#pragma once

namespace audio {

inline constexpr int kRate = 48000;                       

class Source {
public:
    virtual ~Source() = default;
                                                 
    virtual void render(float* out, int n) = 0;
    virtual bool done() const { return false; }
};

}                    

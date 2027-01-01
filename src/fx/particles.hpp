                                                                                               
                                                                                           
                                                                                             
                                                                                                 
#pragma once

#include "rng.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <utility>
#include <vector>

namespace fx {

enum class Kind : std::uint8_t { Smoke, Fire, Blood, Glass, Jet, Plume, Blast, Chip, Spark, Splinter, Rubber, Slab, Dust, Powder, Sawdust, Signal, Trail, Skid, TyreSmoke };

struct Particle {
    glm::dvec3 pos{0.0};
    glm::vec3 vel{0.0f};
    float age = 0.0f, life = 1.0f;
    float size = 0.5f, grow = 0.0f;                      
    float shade = 1.0f;                                                                   
    Kind kind = Kind::Smoke;
    float phase = 0.f;
    double surface = 0.; // Ceiling for indoor smoke, floor for broken panes.
    float tonnes = 0.f;
    std::uint8_t cloud = 0;
    bool anchored=false,majorCollapse=false;
    float lift = 0.f;
    // Tyre volumes carry 8-bit heat above the random [0,2pi) noise phase.
    float tyreHeat() const { return float(int(phase*.125f))/255.f; }
    float fade() const { return age / life; }           
};

                                                                          
struct Source {
    glm::dvec3 at{0.0};
    glm::vec3 vel{0.0f};                             
    float smoke = 0.0f, fire = 0.0f;
    double ceiling = 0.; // Nonzero for indoor smoke pooling under a slab.
    bool seatOfFire=false;
};

class Particles {
public:
    static constexpr std::size_t kMax = 2000;
    static constexpr float kSmokeRate = 22.0f, kFireRate = 45.0f;               

    explicit Particles(std::uint64_t seed = 1) : rng_(seed) {}
                                                                                     
    void update(const std::vector<Source>& sources, glm::vec2 wind, float dt);
                                                                                         
    void burst(glm::dvec3 at,bool bomb=false);
    void splash(glm::dvec3 at, bool entry);
    void shatter(glm::dvec3 at, glm::vec3 dir);
    void cladding(glm::dvec3 centre,glm::vec3 normal,bool sound,double ground);
    void dust(glm::dvec3 at,glm::vec3 outward,float strength,float tonnes=-1.f,bool timber=false,int floors=0);
    void deckDust(glm::dvec3 at,float tonnes,float radius,int floors=1);
    void wallDebris(glm::dvec3 centre,glm::vec3 normal,float width,float height,double ground,
                    float tonnesPerArea=.432f);
    void shatterPane(glm::dvec3 centre, glm::dvec3 right, glm::vec2 half,
                     glm::dvec3 hit, glm::vec3 velocity);
    auto takeGlassBreaks() { return std::exchange(glassBreaks_,{}); }
    void impact(glm::dvec3 at, glm::vec3 dir, Kind material);
    void signal(glm::dvec3 at,float age,float intensity);
    void trail(glm::dvec3 at,glm::vec3 wind,float stretch);
    void skid(glm::dvec3 from,glm::dvec3 to,glm::vec3 normal,float width,float strength);
    void tyreSmoke(glm::dvec3 at,glm::vec3 velocity,float strength,float heat=0.f,
                   glm::vec3 forward={0,0,1},bool dirt=false);
    void flameJet(glm::dvec3 at, glm::vec3 dir, float reach);
    void stream(glm::dvec3 at, glm::vec3 dir, float reach);
    const std::vector<Particle>& all() const { return p_; }
    void clear() { p_.clear(), carry_.clear(), glassBreaks_.clear(); pulse_=0.; }

private:
    void roomFor(std::size_t count);
    void spawn(const Source& s, Kind k);
    Rng rng_;
    double pulse_=0.;
    std::vector<Particle> p_;
    std::vector<glm::dvec3> glassBreaks_;
    std::vector<float> carry_;                                                         
};

}                 

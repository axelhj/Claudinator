#include "fx/particles.hpp"
#include "fx/rubble_dust.hpp"
#include "fx/flame_jet.hpp"
#include "detonation.hpp"

#include <algorithm>
#include <cmath>

namespace fx {

// Prioritize a fresh impact even if adjacent fires have filled the pool.
void Particles::roomFor(std::size_t count) {
    if (p_.size()+count<=kMax) return;
    auto remove=p_.size()+count-kMax;
    // Keep settled mass when fresh shards and fire compete for space.
    // The two broad clouds together use fewer than 5% of the pool.
    std::erase_if(p_,[&](const Particle& p) {
        if (!remove || rubble::broad(p)) return false;
        --remove;
        return true;
    });
}

void Particles::spawn(const Source& s, Kind k) {
    if (p_.size() >= kMax) return;
    Particle p;
    p.kind = k;
    const glm::vec3 jitter(rng_.uniform(-1.0f, 1.0f), rng_.uniform(-1.0f, 1.0f), rng_.uniform(-1.0f, 1.0f));
    p.phase=31.f*jitter.x+13.f*jitter.z;
    p.pos = s.at + glm::dvec3(jitter * 0.25f);
    if (k == Kind::Smoke) {
        p.vel = s.vel * 0.5f + glm::vec3(jitter.x * 0.4f, 1.6f + 0.6f * rng_.uniform(0.0f, 1.0f), jitter.z * 0.4f);
        p.life = rng_.uniform(3.5f, 6.0f);
        p.size = rng_.uniform(0.5f, 0.8f);
        p.grow = rng_.uniform(0.5f, 0.8f);
        p.shade = std::clamp(0.7f - 0.7f * s.fire + rng_.uniform(-0.1f, 0.1f), 0.0f, 1.0f);                      
    } else {
        p.vel = s.vel * 0.8f + glm::vec3(jitter.x * 0.5f, 2.2f + rng_.uniform(0.0f, 1.2f), jitter.z * 0.5f);
        p.life = rng_.uniform(0.45f, 0.9f);
        p.size = rng_.uniform(0.6f, 1.0f);
        p.grow = -0.6f;
        p.shade = rng_.uniform(0.7f, 1.0f);
    }
    if (s.ceiling != 0.) {
        p.surface = s.ceiling;
        p.pos += glm::dvec3(.39f*jitter.x,0.f,.39f*jitter.z);
        p.size *= k == Kind::Smoke ? 1.65f : 1.85f;
        if (k == Kind::Smoke) p.life *= .67f;
    }
    p_.push_back(p);
}

void Particles::burst(glm::dvec3 at,bool bomb) {
    const auto add = [&](Kind k, float speed, float up, float size, float grow, float life, float shade) {
        if (p_.size() >= kMax) return;
        glm::vec3 d(rng_.uniform(-1.0f, 1.0f), rng_.uniform(0.0f, 1.0f), rng_.uniform(-1.0f, 1.0f));
        d = glm::normalize(d + glm::vec3(0.0f, 0.3f, 0.0f));
        Particle p;
        p.kind = k;
        p.phase = 31.f*d.x+13.f*d.z;
        p.pos = at + glm::dvec3(d * 0.6f);
        p.vel = d * speed * rng_.uniform(0.5f, 1.0f) + glm::vec3(0.0f, up, 0.0f);
        p.size = size * rng_.uniform(0.7f, 1.2f);
        p.grow = grow;
        p.life = life * rng_.uniform(0.7f, 1.3f);
        p.shade = shade;
        p_.push_back(p);
    };
    if (bomb) {
        // Fast, white-hot centre. A lower, cooler front rolls outwards
        // ahead of the rising fireball, followed by slower black smoke.
        constexpr int rays=26, tongues=39, count=5+rays+tongues+26+38;
        roomFor(count);
        for (int i=0;i<5;++i) add(Kind::Jet,6.f,3.f,13.f,24.f,.32f,1.28f);
        constexpr float radius=blast::FighterBomb::radius;
        for (int i=0;i<rays;++i) {
            const float a=i*(6.2831853f/rays)+rng_.uniform(-.04f,.04f);
            const glm::vec3 d(std::cos(a),0,std::sin(a));
            const float half=radius*rng_.uniform(.15f,.29f);
            // The outside of each billow reaches the same radius even
            // when its diameter varies. Particle size is a diameter.
            const auto travel=d*(radius-half)+glm::vec3(0,rng_.uniform(.55f,4.4f),0);
            p_.push_back({at,travel,0.f,rng_.uniform(.84f,1.08f),half,half,
                          rng_.uniform(.56f,1.03f),Kind::Blast,a});
        }
        // Fill the volume behind the front with rising lobes. Vary their
        // height and heat so the flash breaks up before it becomes smoke.
        for (int i=0;i<tongues;++i) {
            const float a=i*2.399963f,r=rng_.uniform(3.f,7.f);
            const glm::vec3 d(std::cos(a),0,std::sin(a));
            const auto v=d*rng_.uniform(9.f,16.f)+glm::vec3(0,rng_.uniform(1.f,19.f),0);
            p_.push_back({at+glm::dvec3(d*r),v,0.f,rng_.uniform(.57f,.89f),rng_.uniform(6.f,10.f),
                          1.4f,rng_.uniform(.65f,1.08f),Kind::Jet,a});
        }
        for (int i=0;i<26;++i) add(Kind::Jet,16.f,5.f,5.2f,3.8f,1.26f,.92f);
        for (int i=0;i<38;++i) add(Kind::Smoke,14.f,3.f,3.8f,2.f,8.f,.08f);
        return;
    }
    for (int i = 0; i < 4; ++i) add(Kind::Fire, 1.5f, 0.0f, 6.0f, 3.0f, 0.2f, 0.45f);               
    for (int i = 0; i < 50; ++i) add(Kind::Fire, 7.0f, 3.0f, 2.0f, 1.0f, 1.0f, 0.45f);                 
    for (int i = 0; i < 40; ++i) add(Kind::Smoke, 6.0f, 2.5f, 2.0f, 1.4f, 7.0f, 0.12f);               
}

void Particles::flameJet(glm::dvec3 at, glm::vec3 dir, float reach) {
    // Overlap expanding volumes along the central ray. Fewer samples are
    // needed at the wide end, where their footprints already overlap.
    for (float d=.04f; d<reach && p_.size()<kMax;) {
        const float span=flameDiameter(d);
        const glm::vec3 swirl(rng_.uniform(-1,1),rng_.uniform(-.3f,1.f),rng_.uniform(-1,1));
        const auto drift=swirl*(span*.095f);
        const float life=.15f+.014f*d;
        const float speed=std::min(5.f,(reach-d)/life);
        p_.push_back({at+glm::dvec3(dir*d+drift),dir*speed+swirl*(.4f+.05f*d),0.f,
                      life,span,span*1.35f,1.f-.028f*d,Kind::Jet,rng_.uniform(0,6.28f)});
        d+=span*.46f;
    }
}

void Particles::stream(glm::dvec3 at, glm::vec3 dir, float reach) {
    for (int i = 0; i < 8 && p_.size() < kMax; ++i) {
        const float offset = reach * rng_.uniform(0.0f, 1.0f);
        const glm::vec3 drift(rng_.uniform(-.3f, .3f), rng_.uniform(-.2f, .3f), rng_.uniform(-.3f, .3f));
        p_.push_back({at + glm::dvec3(dir * offset + drift), 2.5f * dir + drift, 0.0f,
                      rng_.uniform(.17f, .4f), .22f + .07f * offset, .8f, .75f, Kind::Fire});
    }
}

void Particles::splash(glm::dvec3 at, bool entry) {
    // Reuse the sky reflections and gravity of the glass effect. These
    // tiny droplets fade by the time they fall back to the surface.
    const int count = entry ? 44 : 14;
    for (int i = 0; i < count && p_.size() < kMax; ++i) {
        const float angle = rng_.uniform(0.f, 6.283185f);
        const glm::vec3 out(std::sin(angle), 0, std::cos(angle));
        const auto vel = out * rng_.uniform(.3f, entry ? 1.9f : 1.1f)
                       + glm::vec3(0, rng_.uniform(.65f, entry ? 2.75f : 1.9f), 0);
        const auto start = at + glm::dvec3(out * rng_.uniform(.03f, entry ? .34f : .12f));
        p_.push_back({start, vel, 0.f, .2f*vel.y, rng_.uniform(.024f,.057f), -.04f,
                      rng_.uniform(.9f,1.3f), Kind::Glass, angle});
    }
}

void Particles::shatter(glm::dvec3 at, glm::vec3 dir) {
    for (int i=0; i<14 && p_.size()<kMax; ++i) {
        const glm::vec3 scatter(rng_.uniform(-1.f,1.f),rng_.uniform(-.7f,1.9f),rng_.uniform(-1.f,1.f));
        p_.push_back({at,scatter+dir*rng_.uniform(-.6f,1.8f),0.f,rng_.uniform(.28f,.58f),
                      rng_.uniform(.045f,.115f),0.f,rng_.uniform(.52f,1.f),Kind::Glass,rng_.uniform(0.f,6.283185f)});
    }
}

// Keep large sections in flight to street level even from a high-rise.
static float flightTime(double height,float lift) {
    return (lift+std::sqrt(lift*lift+19.6f*float(std::max(0.,height))))/9.8f;
}

void Particles::wallDebris(glm::dvec3 centre,glm::vec3 normal,float width,float height,double ground,float tonnesPerArea) {
    const glm::vec3 side(normal.z,0,-normal.x);
    const float yaw=std::atan2(side.z,side.x);
    const int count=std::clamp(int(std::ceil(width/2.1f)),1,10);
    const float step=width/count;
    const bool powder=centre.y>ground+3.1 && (tonnesPerArea==0.f || tonnesPerArea>.05f);
    roomFor((powder ? 6 : 4)*count);
    for (int i=0;i<count;++i) {
        const float span=std::min({1.34f*step,1.08f*height,3.8f});
        const float x=(i+.5f)*step-.5f*width;
        const float y=(i%2 ? -.19f : .19f)*height;
        const auto start=centre+glm::dvec3(side*x+normal*.29f+glm::vec3(0,y,0));
        const auto push=normal*rng_.uniform(1.7f,4.6f)+side*rng_.uniform(-1.3f,1.3f)
                       +glm::vec3(0,rng_.uniform(-1.2f,2.4f),0);
        // Fine material vents from the actual break, while larger pieces
        // continue on to the independent landing event. Crosswind takes the
        // airborne fraction away within a few seconds.
        if (powder) for (float sign:{-1.f,1.f}) {
            const auto plume=start+glm::dvec3(side*(.21f*step*sign));
            const auto vel=.63f*push+side*sign*rng_.uniform(.38f,1.8f);
            p_.push_back({plume,vel,0.f,rng_.uniform(1.82f,2.95f),rng_.uniform(.83f,1.54f),
                          rng_.uniform(3.2f,5.6f),rng_.uniform(.84f,1.23f),Kind::Powder,rng_.uniform(0.f,6.28f)});
        }
        const float size=span*rng_.uniform(.74f,1.f);
        const double base=ground+.06*size;
        p_.push_back({start,push,0.f,flightTime(start.y-base,push.y)+.93f,size,0.f,
                      rng_.uniform(.43f,1.f),Kind::Slab,yaw,base,step*height*tonnesPerArea});
        for (int j=0;j<3;++j) {
            const auto part=push+side*rng_.uniform(-2.f,2.f)+normal*rng_.uniform(.35f,2.9f)
                           +glm::vec3(0,rng_.uniform(-2.2f,1.8f),0);
            p_.push_back({start,part,0.f,rng_.uniform(.7f,1.6f),rng_.uniform(.09f,.47f),0.f,
                          rng_.uniform(.26f,.71f),Kind::Chip,yaw,ground+.025});
        }
    }
}

// A fast sideways surge loses momentum before the fine dust settles.
// Keep the cloud close to the impact height, even in a strong crosswind.
void Particles::deckDust(glm::dvec3 at,float tonnes,float radius) {
    if (tonnes<=0.f) return;
    // A ring of landing points keeps the source aligned to the footprint,
    // even when a busy scene has already culled the individual flying chips.
    constexpr int sites=10;
    const float strength=std::clamp(.65f+.19f*std::sqrt(tonnes),.8f,2.1f);
    for (int i=0;i<sites;++i) {
        const float a=i*.62831853f;
        const glm::vec3 out(std::cos(a),0,std::sin(a));
        dust(at+glm::dvec3(out*radius),out,strength,tonnes/sites);
    }
}

void Particles::dust(glm::dvec3 at,glm::vec3 outward,float strength,float tonnes,bool timber) {
    strength=std::clamp(strength,.38f,2.1f);
    const int count=2+int(2.6f*strength);
    // Soil excavated by a bomb has no associated structural event.
    if (tonnes<0) tonnes=2.f*strength*strength;
    roomFor(count);
    for (int i=0;i<count;++i) {
        const float angle=rng_.uniform(0.f,6.283185f);
        const glm::vec3 spread(std::cos(angle),0,std::sin(angle));
        const auto start=at+glm::dvec3(spread*rng_.uniform(.05f,.64f)+glm::vec3(0,.27f,0));
        auto vel=spread*rng_.uniform(1.3f,4.6f)+outward*rng_.uniform(1.6f,4.2f);
        vel.y=rng_.uniform(.38f,1.98f)*strength;
        if (timber) {
            p_.push_back({start,vel*.71f,0.f,rng_.uniform(2.2f,3.8f),rng_.uniform(.52f,1.18f)*strength,
                          rng_.uniform(.83f,1.34f)*strength,rng_.uniform(.44f,.72f),Kind::Sawdust,angle,at.y,tonnes/count});
        } else {
            p_.push_back({start,vel,0.f,rng_.uniform(4.6f,7.3f),rng_.uniform(1.18f,2.1f)*strength,
                          rng_.uniform(1.1f,2.4f)*strength,rng_.uniform(.68f,1.16f),Kind::Dust,angle,at.y,tonnes/count});
        }
    }
}

void Particles::cladding(glm::dvec3 centre,glm::vec3 normal,bool sound,double ground) {
    roomFor(17);
    if (sound && glassBreaks_.size()<16) glassBreaks_.push_back(centre);
    const glm::vec3 side(normal.z,0,-normal.x);
    const float yaw=std::atan2(side.z,side.x);
    for (int i=0;i<17;++i) {
        const auto offset=normal*.17f+side*rng_.uniform(-.65f,.65f)+glm::vec3(0,rng_.uniform(-.78f,.78f),0);
        const auto velocity=normal*rng_.uniform(1.7f,6.8f)+offset*3.f+glm::vec3(0,1.4f,0);
        const float size=i<3 ? rng_.uniform(.63f,1.46f) : rng_.uniform(.055f,.24f);
        const auto at=centre+glm::dvec3(offset);
        const float life=i<5 ? flightTime(at.y-ground,velocity.y)+1.f : rng_.uniform(1.5f,2.7f);
        p_.push_back({at,velocity,0.f,life,size,0.f,rng_.uniform(.65f,1.f),Kind::Glass,yaw,ground+.015});
    }
}

void Particles::shatterPane(glm::dvec3 centre,glm::dvec3 right,glm::vec2 half,
                             glm::dvec3 hit,glm::vec3 velocity) {
    // One positional sound for the pane, even if a fire has filled the particle pool.
    if (glassBreaks_.size()<16) glassBreaks_.push_back(hit);
    constexpr int columns=20, rows=12, chips=32, count=columns*rows+chips;
    roomFor(count);
    const auto force=velocity*std::min(.78f,15.f/std::max(.01f,glm::length(velocity)));
    const float yaw=float(std::atan2(right.z,right.x));
    for (int i=0;i<count;++i) {
        const bool chip=i>=columns*rows;
        const double u=(i%columns+rng_.uniform(.1f,.9f))*2./columns-1.;
        const double v=(i/columns+rng_.uniform(.1f,.9f))*2./rows-1.;
        const auto start=chip ? hit : centre+right*(u*half.x)+glm::dvec3(0,v*half.y,0);
        const auto radial=glm::vec3(start-hit);
        const float strength=1.f/(1.f+.25f*glm::dot(radial,radial));
        const auto scatter=glm::vec3(rng_.uniform(-1.9f,1.9f),rng_.uniform(-.65f,3.8f),rng_.uniform(-1.9f,1.9f));
        const auto push=force*(strength*rng_.uniform(.48f,1.12f));
        const auto velocityOut=push+(scatter+radial*.8f)*(.23f+strength);
        const float size=chip ? rng_.uniform(.038f,.14f) : rng_.uniform(.22f,.53f)*(1.f-.35f*strength);
        p_.push_back({start,velocityOut,0.f,rng_.uniform(1.16f,1.92f),size,0.f,rng_.uniform(.45f,1.f),
                      Kind::Glass,yaw,centre.y-half.y+.015});
    }
}

void Particles::impact(glm::dvec3 at, glm::vec3 dir, Kind material) {
    // Metal sheds a few cold chips among the short-lived hot sparks.
    const bool metal=material==Kind::Spark;
    for (int i = 0; i < 10 && p_.size() < kMax; ++i) {
        const glm::vec3 spray(rng_.uniform(-1.3f, 1.3f), rng_.uniform(-.2f, 1.7f), rng_.uniform(-1.3f, 1.3f));
        const auto kind=metal && i%3==0 ? Kind::Chip : material;
        const bool spark=kind==Kind::Spark;
        const float life=spark ? rng_.uniform(.055f,.14f) : rng_.uniform(.2f,.43f);
        const auto kick=spray-dir*rng_.uniform(.5f,2.3f);
        p_.push_back({at-glm::dvec3(dir*.035f),kick*(spark ? 3.2f : 1.f),0.f,life,
                      rng_.uniform(.04f,.09f),-.02f,rng_.uniform(.55f,1.f),kind,rng_.uniform(0.f,6.283185f)});
    }
}

void Particles::update(const std::vector<Source>& sources, glm::vec2 wind, float dt) {
    if (dt <= 0.0f) return;
    std::erase_if(p_,[](const Particle& p){return p.anchored;});
    rubble::raise(p_);
    // Reserve a flame at each ignition before allocating the animated
    // plume budget. No fire competes for simulation time with the effects.
    const auto count=std::size_t(std::count_if(sources.begin(),sources.end(),
        [](const Source& s){return s.seatOfFire && s.fire>0.f;}));
    pulse_=std::fmod(pulse_+dt,6.283185307179586);
    if (count>=24) {
        const auto seats=std::min(count,kMax*3/4);
        roomFor(seats);
        std::size_t placed=0;
        for (const auto& source:sources) {
            if (!source.seatOfFire || source.fire<=0.f) continue;
            const auto loc=source.at;
            const float phase=float(std::remainder(.78*loc.x+2.35*loc.z+loc.y,6.283185));
            const float scale=std::clamp(source.fire,.22f,1.35f);
            const float beat=std::sin(11.f*float(pulse_)+phase),flutter=std::sin(19.f*float(pulse_)-2.f*phase);
            Particle flame;
            flame.kind=Kind::Fire;
            const auto drift=glm::clamp(wind,glm::vec2(-10),glm::vec2(10))*(.022f+.009f*beat);
            flame.pos=loc+glm::dvec3(drift.x,.39+.11*beat,drift.y)*double(scale);
            flame.phase=phase+.13f*flutter;
            flame.shade=.88f+.076f*flutter;
            flame.size=(1.48f+.18f*beat+.08f*flutter)*scale;
            flame.age=.24f+.064f*beat;
            flame.anchored=true;
            p_.push_back(flame);
            if (++placed>=seats) break;
        }
    }
    const float rateScale=count>=24 ? std::min(1.f,12.f/float(sources.size())) : 1.f;
    carry_.resize(sources.size() * 2, 0.0f);
    for (std::size_t i = 0; i < sources.size(); ++i)
        for (const Kind k : {Kind::Smoke, Kind::Fire}) {
            const float rate = k == Kind::Smoke ? sources[i].smoke * kSmokeRate : sources[i].fire * kFireRate;
            float& owed = carry_[i * 2 + (k == Kind::Fire)];
            owed += rate * dt * rateScale;
            for (; owed >= 1.0f; owed -= 1.0f) spawn(sources[i], k);
        }
    const glm::vec3 w(wind.x, 0.0f, wind.y);
    struct Landing { glm::dvec3 at; float strength,tonnes; };
    std::vector<Landing> impacts;
    for (Particle& p : p_) {
        if (p.anchored) continue;
        p.age += dt;
        if (p.kind==Kind::Powder) {
            const auto breeze=.84f*w-glm::vec3(0,.63f,0);
            const auto relative=p.vel-breeze;
            const float decay=std::exp(-1.28f*dt);
            p.pos+=glm::dvec3(breeze*dt+relative*((1.f-decay)/1.28f));
            p.vel=breeze+relative*decay;
            p.size+=p.grow*(std::exp(-1.65f*(p.age-dt))-std::exp(-1.65f*p.age));
            continue;
        }
        if (p.kind==Kind::Dust || p.kind==Kind::Sawdust) {
            if (rubble::broad(p)) {
                rubble::roll(p,w,dt);
                continue;
            }
            const float drag=1.f-std::exp(-1.48f*dt);
            p.vel=glm::mix(p.vel,.29f*w-glm::vec3(0,.18f,0),drag);
            p.pos+=glm::dvec3(p.vel*dt);
            p.pos.y=std::max(p.surface+.16,p.pos.y);
            p.size+=p.grow*dt/(1.f+1.6f*p.age);
            continue;
        }
        if (p.kind==Kind::Blast) {
            // Integrate an expanding, decelerating front independently
            // of frame time and wind. The rising core takes over above it.
            const auto remaining=[](float age) {
                const float f=std::max(0.f,1.f-age/.46f);
                return f*f;
            };
            const float step=remaining(p.age-dt)-remaining(p.age);
            p.pos+=glm::dvec3(p.vel*step);
            p.size+=p.grow*step;
            continue;
        }
        if (p.kind == Kind::Blood || p.kind == Kind::Glass || p.kind>=Kind::Chip) {
            p.vel.y -= 9.8f * dt;
            p.pos += glm::dvec3(p.vel * dt);
            if (p.surface!=0. && p.pos.y<p.surface) {
                p.pos.y=p.surface;
                if (p.kind==Kind::Slab && p.vel.y< -4.f && p.age<=p.life) {
                    impacts.push_back({p.pos,.38f+p.size*.34f,p.tonnes});
                    p.tonnes=0.f; // Never charge a second bounce.
                }
                p.vel*=p.kind==Kind::Slab ? glm::vec3(.26f,-.055f,.26f) : glm::vec3(.62f,-.21f,.62f);
                if (p.vel.y<.28f) p.vel=glm::vec3(0.f);
            }
            p.size = std::max(p.size + p.grow * dt, .02f);
            continue;
        }
                                                                                      
        const float drag = p.kind == Kind::Smoke ? 0.8f : 0.4f, lift = p.kind == Kind::Smoke ? 0.35f : p.kind == Kind::Jet ? 8.f : 1.5f;
        const auto drift = p.surface != 0. ? glm::vec3(0.f) : w;
        p.vel += (drift - p.vel) * std::min(drag * dt, 1.0f) * glm::vec3(1.0f, 0.5f, 1.0f) + glm::vec3(0.0f, lift * dt, 0.0f);
        p.pos += glm::dvec3(p.vel * dt);
        p.size = std::max(p.size + p.grow * dt, 0.05f);
        if (p.surface != 0. && p.pos.y > p.surface - .38 * p.size) {
            p.pos.y = p.surface - .38 * p.size;
            p.vel.y = 0.f;
        }
    }
    std::erase_if(p_, [](const Particle& p) { return p.age >= p.life; });
    // The effect can evict old particles, so emit only after iteration.
    for (const auto& impact:impacts) dust(impact.at,{},impact.strength,impact.tonnes);
}

}                 

#pragma once

#include "fx/particles.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace fx::rubble {

// A block is covered with the same bounded number of overlapping billows
// at any scale. A second independent collapse can run alongside it.
inline constexpr int kLobes=48,kMaxBroad=2*kLobes;
inline constexpr float kReferenceTonnes=72.f,kSurgeTonnes=27.f;
inline bool broad(const Particle& p) { return p.kind==Kind::Dust && p.cloud!=0; }

// Equal volumes of entrained dust give similar optical depth. Increasing
// the mass therefore increases all three dimensions by its cube root,
// then increases the visible column through each lobe by the same factor.
// Beyond the spatial cap the extra mass thickens and prolongs the cloud.
struct Profile {
    float range,density,life;
};

inline Profile profile(float tonnes) {
    const float relative=std::max(.01f,tonnes/kReferenceTonnes);
    const float scale=std::clamp(std::cbrt(relative),.47f,2.85f);
    const float column=relative/(scale*scale);
    return {scale,std::clamp(column,.53f,4.2f),
            std::clamp(std::pow(relative,.24f),.68f,2.65f)};
}

struct Bank {
    glm::dvec3 centre{};
    float tonnes=0,age=0;
    int count=0;
};

inline void raise(std::vector<Particle>& particles) {
    std::array<glm::dvec3,6> sites{};
    std::array<Bank,2> banks{};
    int count=0;
    for (const auto& p:particles) {
        if (p.kind!=Kind::Dust) continue;
        if (broad(p)) {
            auto& bank=banks[p.cloud-1];
            bank.centre+=glm::dvec3(p.pos.x,p.surface,p.pos.z);
            bank.tonnes+=p.tonnes;
            bank.age+=p.fade();
            ++bank.count;
        } else if (p.age==0.f && p.tonnes>0.f && count<int(sites.size())) {
            int i=0;
            while (i<count && glm::distance(sites[i],p.pos)>40.) ++i;
            if (i==count) sites[count++]=p.pos;
        }
    }
    if (!count) return;
    for (auto& b:banks) if (b.count) {
        b.centre/=double(b.count);
        b.age/=b.count;
    }
    for (int k=0;k<count;++k) {
        // Several wall pieces and staggered decks may touch down over
        // successive ticks. Consume each tonne only once, even when two
        // nearby landing sites overlap or the source is the same address.
        const auto eligible=[&](const Particle& p) {
            return p.kind==Kind::Dust && !broad(p) && p.tonnes>0.f && p.age<=1.25f &&
                   std::abs(p.surface-sites[k].y)<4. && glm::distance(p.pos,sites[k])<40.;
        };
        std::array<std::size_t,kLobes> picked{};
        glm::dvec3 centre{};
        double span=0.;
        float mass=0.f;
        int n=0;
        for (std::size_t j=particles.size();j--;) {
            const auto& p=particles[j];
            if (!eligible(p)) continue;
            span=std::max(span,glm::distance(p.pos,sites[k]));
            centre+=glm::dvec3(p.pos.x,p.surface,p.pos.z)*double(p.tonnes);
            mass+=p.tonnes;
            if (n<kLobes) picked[n++]=j;
        }
        if (!n || mass<=0.f) continue;
        centre/=double(mass);
        int slot=-1,empty=-1;
        double closest=47.;
        for (int i=0;i<2;++i) {
            const auto& b=banks[i];
            if (!b.count) { empty=i; continue; }
            const double d=glm::distance(b.centre,centre);
            if (d>=closest || std::abs(b.centre.y-centre.y)>6.) continue;
            closest=d;
            slot=i;
        }
        if (slot<0) {
            if (empty<0 || mass<kSurgeTonnes || span<4. ||
                particles.size()+(kLobes-n)>Particles::kMax) continue;
            slot=empty;
        }
        auto& bank=banks[slot];
        const auto id=std::uint8_t(slot+1);
        for (auto& p:particles) if (eligible(p)) p.tonnes=0.f;
        if (bank.count) {
            // Old material settles. Newly arrived material adds momentum
            // and lifetime to these lobes without snapping them to a new
            // position or allocating another full-screen set of quads.
            const float settled=glm::smoothstep(.42f,1.f,bank.age);
            const float prior=bank.tonnes*(1.f-settled);
            const float total=prior+mass;
            const float fresh=mass/total;
            const auto target=profile(total);
            const auto from=profile(bank.tonnes);
            for (auto& p:particles) if (p.cloud==id && broad(p)) {
                const auto away=glm::vec3(p.pos-bank.centre)*glm::vec3(1,0,1);
                const float range=std::max(.9f,glm::length(away));
                p.vel+=away/range*(std::max(0.f,target.range-from.range)*14.f+fresh*1.7f);
                p.grow*=target.range/from.range;
                p.shade=1.51f+(p.shade-1.51f)*(target.density/from.density);
                p.life*=target.life/from.life;
                // Keep the expansion continuous. Extend the material's
                // remaining life instead of restarting the initial fade.
                if (p.fade()>.37f) p.age=glm::mix(p.age,.37f*p.life,fresh);
                p.tonnes=total/bank.count;
            }
            bank.tonnes=total;
            bank.age=std::min(bank.age,.42f);
            continue;
        }
        const float turn=particles[picked[0]].phase;
        const auto target=profile(mass);
        Rng rng(rng::hash(0xD057,int(centre.x),int(centre.z),int(turn*1000.f)));
        for (int i=0;i<kLobes;++i) {
            const float a=turn+i*2.399963f+rng.uniform(-.07f,.07f);
            const glm::vec3 out(std::cos(a),0,std::sin(a));
            const float r=std::sqrt((i+.4f)/kLobes);
            const auto v=out*(r*rng.uniform(18.9f,21.6f)*target.range);
            const auto start=centre+glm::dvec3(out*(r*3.5f))+glm::dvec3(0,.36,0);
            const Particle next{start,v,0.f,rng.uniform(16.f,23.f)*target.life,3.6f,
                                rng.uniform(22.f,31.f)*target.range,1.51f+rng.uniform(.49f,.95f)*target.density,
                                Kind::Dust,rng.uniform(0.f,6.28f),centre.y,mass/kLobes,id};
            if (i<n) particles[picked[i]]=next;
            else particles.push_back(next);
        }
        bank={centre,mass,0.f,kLobes};
    }
}

inline void roll(Particle& p,glm::vec3 wind,float dt) {
    constexpr float drag=.40f;
    const auto drift=wind*.29f;
    const auto relative=p.vel-drift;
    const float decay=std::exp(-drag*dt);
    p.pos+=glm::dvec3(drift*dt+relative*((1.f-decay)/drag));
    p.vel=drift+relative*decay;
    const float settling=glm::smoothstep(.42f,1.f,p.fade());
    // Integrate from the current extent, so a second floor landing
    // expands the existing cloud without a one-frame jump in height.
    p.size+=(3.6f+p.grow-p.size)*(1.f-std::exp(-.67f*dt));
    const float scale=std::clamp((p.size-3.6f)/26.5f,0.f,2.45f);
    const float rise=(2.45f+.46f*std::sin(p.phase+p.age*.84f))*scale;
    p.pos.y=p.surface+.36+rise*(1.f-.8f*settling);
}
}

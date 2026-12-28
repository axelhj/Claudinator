#pragma once

#include "battle_host.hpp"
#include "dugout.hpp"

#include <span>
#include <unordered_map>

namespace battle {

// The host supplies orders and permanent personnel IDs. This class
// assigns local guard posts and runs the short journeys between them.
class Crew {
public:
    static glm::dvec2 map(const Dugout& d,const Unit& u);
    std::optional<Person> place(const Unit& u,Key k,const Dugout* d,double now,std::span<const Unit> roster,
                                bool playerClimbing=false);
    std::uint32_t lastSite(Key k) const;
    void casualty(Person& dead) const;
    void forget(int side,int group);
private:
    struct Section {
        Dugout d;
        double last=-1.;
        std::array<int,7> occupants{};
        std::array<float,24> exit{};
        int changing=0,chair=0;
        float progress=0.f;
        bool descending=false,waiting=false;
        void update(double now,const Unit& u,std::span<const Unit> roster,bool leaving,bool playerClimbing);
        std::optional<Person> position(const Unit& u,Key k) const;
    };
    std::unordered_map<Key,Section> sections_;
};

}

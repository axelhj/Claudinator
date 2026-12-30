#pragma once

#include "damage.hpp"

namespace fire {

// Lazily partition a stand into 16 m squares. Share exactly the same
// neighbourhood query in live cells and in the background simulation.
// Loading a grove without a fire costs no allocation or preprocessing.
class Neighbours {
    static constexpr int side=16, count=side*side;
    static constexpr double width=grid::kCellSize/double(side);
    // Prefix offsets, followed by the indices in each square. Keep the
    // original stand intact for physics, tree removal and saved positions.
    std::vector<std::uint32_t> order_;

    std::vector<std::uint32_t> ends_;
    double at_=-1.;

    static int bin(double x) { return std::clamp(int(x/width),0,side-1); }
    static int key(const Trunk& t) { return bin(t.base.x)+side*bin(t.base.z); }

    void partition(const std::vector<Trunk>& stand) {
        order_.resize(count+1+stand.size());
        for (auto& t:stand) ++order_[key(t)+1];
        order_[0]=count+1;
        for (int i=0;i<count;++i) order_[i+1]+=order_[i];
        // Reverse insertion makes order stable within every square.
        for (auto i=stand.size();i>0;--i) order_[--order_[key(stand[i-1])+1]]=std::uint32_t(i-1);
        for (int i=0;i<count;++i) order_[i]=order_[i+1];
        order_[count]=std::uint32_t(order_.size());
    }

public:
    template<class Visit>
    void each(const std::vector<Trunk>& stand,glm::dvec2 at,double radius,double time,Visit visit) {
        const auto within=[&](const Trunk& t) {
            const double x=at.x-t.base.x,z=at.y-t.base.z;
            return std::abs(x)<=radius && std::abs(z)<=radius && visit(t);
        };
        if (stand.size()<64) {
            for (const auto& t:stand) within(t);
            return;
        }
        if (order_.empty()) partition(stand);
        // A tree already alight cannot be lit again in this update.
        // Retire that candidate from its square for the rest of the wave.
        // Swapping retains every index for the next update, even after
        // a cell changes hands between the two simulations.
        if (at_!=time || ends_.empty()) {
            ends_.assign(order_.begin()+1,order_.begin()+count+1);
            at_=time;
        }
        const int west=bin(at.x-radius),east=bin(at.x+radius);
        for (int z=bin(at.y-radius);z<=bin(at.y+radius);++z) for (int x=west;x<=east;++x) {
            const int square=z*side+x;
            auto& stop=ends_[square];
            for (auto i=order_[square];i<stop;) {
                if (within(stand[order_[i]])) std::swap(order_[i],order_[--stop]);
                else ++i;
            }
        }
    }
};

} // namespace fire

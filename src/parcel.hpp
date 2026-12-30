#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstdint>

namespace town {

// The frontage is always edge zero, looking towards local +y. Preserve
// clockwise order so the same edges work for walls, foundations, roofs,
// physics and clipping. The rectangle stays as a conservative broad phase.
template<class T>
struct ParcelRing {
    using Point=glm::vec<2,T>;
    std::array<Point,5> vertices{};
    int count=0;

    const Point& operator[](int i) const { return vertices[std::size_t(i)]; }
    const Point& next(int i) const { return (*this)[i+1==count ? 0 : i+1]; }
    const Point* begin() const { return vertices.data(); }
    const Point* end() const { return begin()+count; }

    bool contains(Point q,T margin=T(0)) const {
        for (int i=0;i<count;++i) {
            const auto v=next(i)-(*this)[i], d=q-(*this)[i];
            if (v.x*d.y-v.y*d.x>-margin*glm::length(v)) return false;
        }
        return true;
    }
};

// One byte per site including the direction and extent of the taper.
// A court is a single legal lot with two separately occupied buildings.
enum class Profile : std::uint8_t { Box, Triangle, Splay, Skew, Bevel, Court, StreetWing, RearWing };

struct Outline {
    Profile shape:3=Profile::Box;
    std::uint8_t tilt:5=0;

    bool angular() const { return shape!=Profile::Box; }
    bool frontCut() const { return shape==Profile::Bevel && (tilt&1); }
    bool paired() const { return shape==Profile::StreetWing || shape==Profile::RearWing; }
    int sides() const { return shape==Profile::Triangle ? 3 : shape==Profile::Bevel ? 5 : 4; }

    template<class T>
    ParcelRing<T> ring(glm::vec<2,T> lo,glm::vec<2,T> hi) const {
        const T t=T(tilt)/T(31), w=hi.x-lo.x, d=hi.y-lo.y;
        const T amount=glm::abs(t*T(2)-T(1));
        T front=T(0),back=T(0);
        if (shape==Profile::Splay) front=w*(T(.057)+T(.091)*t);
        if (shape==Profile::Court) back=w*(T(.088)+T(.057)*t);
        if (shape==Profile::StreetWing) back=w*(T(.044)+T(.029)*t);
        if (shape==Profile::RearWing) front=w*(T(.058)+T(.04)*t);
        ParcelRing<T> r;
        auto& v=r.vertices;
        r.count=sides();
        v[0]={lo.x+front,hi.y};
        v[1]={hi.x-front,hi.y};
        v[2]={hi.x-back,lo.y};
        v[3]={lo.x+back,lo.y};
        if (shape==Profile::Triangle) {
            v[2].x=(lo.x+hi.x)*T(.5)+w*(t-T(.5))*T(.135);
        } else if (shape==Profile::Skew) {
            const T cut=w*(T(.18)+amount*T(.17));
            if (tilt<16) v[2].x-=cut;
            else v[3].x+=cut;
        } else if (shape==Profile::Bevel) {
            const T bevel=T(.22)+amount*T(.151);
            const T depth=d*(T(.61)-bevel);
            if (frontCut()) {
                // For a corner on the cross street, turn the glazing
                // through a fifth face between the two pavements.
                if (tilt<16) {
                    v[4]=v[3];
                    v[3]=v[2];
                    v[2].y=hi.y-depth;
                    v[1].x-=bevel*w;
                } else {
                    v[4]={lo.x,hi.y-depth};
                    v[0].x+=bevel*w;
                }
            } else {
                v[4]=v[3];
                if (tilt<16) {
                    v[3]={hi.x-bevel*w,lo.y};
                    v[2].y+=depth;
                } else {
                    v[3].x+=bevel*w;
                    v[4].y+=depth;
                }
            }
        }
        return r;
    }
};
static_assert(sizeof(Outline)==1);

} // namespace town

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
    static constexpr int capacity=7;
    std::array<Point,capacity> vertices{};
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
    // A group of narrow twin sites has two faceted, convex alley faces.
    // Keep the 16 wide variants straight for cellar shops and stairs.
    bool winding() const { return (paired() || shape==Profile::Court) && tilt>=7 && tilt<=13; }
    bool curved() const { return paired() && winding(); }
    int sides() const {
        if (curved()) return 7;
        if (shape==Profile::Triangle) return 3;
        if (shape!=Profile::Bevel) return 4;
        if (tilt==8 || tilt==22) return 6;
        return tilt==10 || tilt==20 ? 7 : 5;
    }

    template<class T>
    void bend(ParcelRing<T>& r,T depth) const {
        auto& v=r.vertices;
        const auto start=v[2],end=v[3];
        const bool street=shape==Profile::StreetWing;
        // One proud rear wall sweeps around the inside of the bend. The
        // other is flatter, with both aligned at the narrowest station.
        const bool inside=street==bool(tilt&1);
        const auto rise=inside ? glm::min(depth*T(.322),T(2.84)+T(.23)*T(tilt%4)) : T(.28);
        for (int i=1;i<=4;++i) v[2+i]=glm::mix(start,end,T(i)*T(.25));
        for (int i=0;i<5;++i) {
            const T t=T(i)*T(.5)-T(1);
            v[2+i].y+=rise*t*t;
        }
    }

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
        if (curved()) bend(r,d);
        else if (shape==Profile::Triangle) {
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
                // A broad radius corner gets two or three shallow bays
                // where a single diagonal would normally meet the side.
                // Keep the full street face and its entrance unchanged.
                const bool right=tilt<16;
                const auto radius=bevel*w;
                const T x=right ? hi.x-radius : lo.x+radius;
                const int start=right ? 2 : 3,last=r.count-1;
                if (right) {
                    v[last]=v[3];
                    v[last-1]={x,lo.y};
                    v[2].y+=depth;
                } else {
                    v[last]={lo.x,lo.y+depth};
                    v[3].x=x;
                }
                const T sign=right ? T(1) : T(-1);
                const auto arc=[&](T u,T v) {
                    return glm::vec<2,T>{x+sign*radius*u,lo.y+depth*(T(1)-v)};
                };
                if (r.count==6) v[start+1]=arc(T(.7071067811865475),T(.7071067811865475));
                if (r.count==7) {
                    constexpr T c=T(.8660254037844386);
                    v[start+(right ? 1 : 2)]=arc(c,T(.5));
                    v[start+(right ? 2 : 1)]=arc(T(.5),c);
                }
            }
        }
        return r;
    }
};
static_assert(sizeof(Outline)==1);

} // namespace town

#pragma once

#include "map_stroke.hpp"

TEST_CASE("map lines keep half-pixel spacing and the original pen footprint at tile edges") {
    using Point=glm::dvec2;
    constexpr int n=64;
    const Point origin(5432108.74,-9754320.48);
    std::vector<std::uint8_t> pixels(4*n*n,255),reference=pixels;
    Rng r(0x129dac);
    for (double pitch:{.5,1.,1.25,2.,2.34375,8.,2048.}) {
        const double half=n*.5*pitch;
        town::MapStroke draw(pixels,n,half,origin);
        for (int j=0;j<120;++j) {
            const auto ink=glm::dvec3{r.uniform(),r.uniform(),r.uniform()};
            const double radius=std::array{.23,.4,.75,1.,1.15,3.,4.9,11.,13.,26.}[j%10];
            const auto sample=[&] { return Point{r.uniform(-2.f,2.f),r.uniform(-2.f,2.f)}*half; };
            Point a=sample(),b=sample();
            if (j<10) b=a;
            else if (j<20) b.x=a.x;
            else if (j<30) b.y=a.y;
            else if (j<40) a={-half*3.,0.},b=-a;
            else if (j<60) a={0.,-half*3.},b=-a;
            else if (j<80) {
                a={-half*5.,-half*5.};
                b=-a;
            } else if (j<100) {
                a=glm::round(a*2.)*.5;
                b=glm::round(b*2.)*.5;
            }
            a+=origin;
            b+=origin;
            draw(a,b,radius,ink);
            const double length=glm::length(b-a);
            const int reach=int(std::ceil(radius));
            for (double s=0.;s<=length;s+=pitch*.5) {
                const Point p=a+(b-a)*(length>0. ? s/length : 0.);
                const auto q=(p-origin+half)*(n/(2.*half));
                const auto cell=glm::ivec2(glm::floor(q));
                for (int y=std::max(0,cell.y-reach);y<=std::min(n-1,cell.y+reach);++y)
                    for (int x=std::max(0,cell.x-reach);x<=std::min(n-1,cell.x+reach);++x) {
                        if (glm::length(Point(x+.5,y+.5)-q)>radius+.5) continue;
                        for (int c=0;c<3;++c) reference[4*(y*n+x)+c]=std::uint8_t(ink[c]*255.+.5);
                    }
            }
            CAPTURE(pitch);
            CAPTURE(radius);
            CAPTURE(j);
            const auto mismatch=std::mismatch(pixels.begin(),pixels.end(),reference.begin());
            const auto index=mismatch.first-pixels.begin();
            CAPTURE(index);
            REQUIRE(index==int(reference.size()));
        }
    }
}

#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace town {

// The same pen stamps sampled every half pixel on all local map tiles.
// Clip to a tile's margin first, keeping the sample phase anchored to
// the world segment. For wide roads combine overlapping spans before
// touching image memory. All ink on a single segment is opaque.
class MapStroke {
    using Point=glm::dvec2;
    using Pixel=std::array<std::uint8_t,4>;
    struct Row {
        int begin=0,end=-1;
    };

    std::vector<std::uint8_t>& image_;
    std::vector<Row> rows_;
    Point origin_;
    double half_,pitch_,scale_;
    int size_;

    void span(int y,int a,int b,const Pixel& ink) {
        auto* pixel=image_.data()+4*(std::size_t(y)*size_+a);
        for (int x=a;x<=b;++x,pixel+=4) std::memcpy(pixel,ink.data(),ink.size());
    }

public:
    MapStroke(std::vector<std::uint8_t>& pixels,int size,double half,Point origin)
        :image_(pixels),rows_(size),origin_(origin),half_(half),
         pitch_(2.*half/size),scale_(size/(2.*half)),size_(size) {}

    void operator()(Point a,Point b,double radius,glm::dvec3 color) {
        const double margin=half_+(radius+1.)*pitch_;
        if (glm::any(glm::greaterThan(glm::min(a,b),origin_+margin)) ||
            glm::any(glm::lessThan(glm::max(a,b),origin_-margin))) return;
        const auto axis=b-a;
        double lo=0.,hi=1.;
        for (int j=0;j<2;++j) if (axis[j]!=0.) {
            const double enter=(origin_[j]-margin-a[j])/axis[j];
            const double exit=(origin_[j]+margin-a[j])/axis[j];
            lo=std::max(lo,std::min(enter,exit));
            hi=std::min(hi,std::max(enter,exit));
        }
        if (lo>hi) return;

        Pixel ink{0,0,0,255};
        for (int j=0;j<3;++j) ink[j]=std::uint8_t(std::clamp(color[j],0.,1.)*255.+.5);
        const double length=glm::length(axis),step=pitch_*.5;
        const double first=std::floor(lo*length/step)*step;
        const double last=std::min(length,hi*length+step);
        const int r=int(std::ceil(radius));
        const double reach=radius+.5;
        int bottom=size_,top=-1;
        for (double t=first;t<=last;t+=step) {
            const Point pos=a+axis*(length>0. ? t/length : 0.);
            const Point q=(pos-origin_+half_)*scale_;
            const glm::ivec2 cell(glm::floor(q));
            const int x0=std::max(0,cell.x-r),x1=std::min(size_-1,cell.x+r);
            const int y0=std::max(0,cell.y-r),y1=std::min(size_-1,cell.y+r);
            if (x1<x0 || y1<y0) continue;
            bottom=std::min(bottom,y0);
            top=std::max(top,y1);
            for (int y=y0;y<=y1;++y) {
                const double dy=y+.5-q.y;
                const double square=reach*reach-dy*dy;
                if (square<0.) continue;
                const double width=std::sqrt(square);
                // Round outwards, then use the pen's radial test at
                // both ends. This retains tangent pixels on the last
                // row even at non-binary minimap scale factors.
                int left=std::max(x0,int(std::floor(q.x-.5-width)));
                int right=std::min(x1,int(std::ceil(q.x-.5+width)));
                if (glm::length(Point(left+.5-q.x,dy))>reach) ++left;
                if (glm::length(Point(right+.5-q.x,dy))>reach) --right;
                if (left>right) continue;
                Row& row=rows_[y];
                if (row.end<row.begin) row={left,right};
                else if (row.begin>right+1 || row.end<left-1) {
                    span(y,row.begin,row.end,ink);
                    row={left,right};
                } else {
                    row.begin=std::min(row.begin,left);
                    row.end=std::max(row.end,right);
                }
            }
        }
        for (int y=bottom;y<=top;++y) {
            Row& row=rows_[y];
            if (row.end<row.begin) continue;
            span(y,row.begin,row.end,ink);
            row={};
        }
    }
};

}

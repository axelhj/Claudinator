#pragma once

#include "gen/road_parts.hpp"

#include <algorithm>
#include <array>

namespace gen::roadparts {

// A graded bend is a twisted quad. Projecting a dash using just its
// station puts parts of it under the asphalt. Split on the same A-C
// diagonal as MeshBuilder::quad and lift each part from its own plane.
inline void paintBand(Ctx& c, const std::array<glm::dvec2, 4>& stripe,
                      glm::dvec2 a, glm::dvec2 b, glm::dvec2 d, glm::dvec2 e,
                      double ha, double hb, double hd, double he) {
    const auto cross = [](glm::dvec2 u, glm::dvec2 v) { return u.x * v.y - u.y * v.x; };
    const auto side = [&](glm::dvec2 p) { return cross(d - a, p - a); };
    const auto face = [&](glm::dvec2 tip, double h) {
        const double area = side(tip);
        if (std::abs(area) < 1e-10) return;
        const auto vertex = [&](glm::dvec2 p) {
            const double along = cross(p - a, tip - a) / area;
            const double across = side(p) / area;
            return c.local(p, ha + along * (hd - ha) + across * (h - ha) + kMarkLift);
        };
        std::array<glm::vec3, 6> polygon;
        std::size_t n = 0;
        auto prev = stripe.back();
        double v = side(prev);
        for (auto p : stripe) {
            const double w = side(p);
            if (v * w < 0.) polygon[n++] = vertex(glm::mix(prev, p, v / (v - w)));
            if (w * area >= 0.) polygon[n++] = vertex(p);
            prev = p;
            v = w;
        }
        for (std::size_t i = 2; i < n; ++i)
            c.m.tri(polygon[0], polygon[i - 1], polygon[i], {0, 0}, {1, 0}, {1, 1});
    };
    face(b, hb);
    face(e, he);
}

template<class Strip>
void motorwayPaint(Ctx& c, const Strip& s, double t0, double t1,
                   const std::vector<double>& h0, const std::vector<double>& h1,
                   double start, double end, double left, double right) {
    for (std::size_t i = 0; i + 1 < s.offsets.size(); ++i) {
        const double lo = s.offsets[i], hi = s.offsets[i + 1];
        const double x = std::max(lo, left), y = std::min(hi, right);
        if (x >= y) continue;
        const auto point = [&](double t, double offset) {
            return glm::mix(s.at(t0, offset), s.at(t1, offset), (t - t0) / (t1 - t0));
        };
        paintBand(c, {point(start, x), point(start, y), point(end, y), point(end, x)},
                  s.at(t0, lo), s.at(t0, hi), s.at(t1, hi), s.at(t1, lo),
                  h0[i], h0[i + 1], h1[i + 1], h1[i]);
    }
}

struct Line {
    double offset;
    const Surface* surface;
    double dash, period;
    const Near* near=nullptr;
    const town::Road* road=nullptr;
};
template<class Strip>
void emitMarkings(Ctx& c, const Strip& s, double t0, double t1, const std::vector<double>& h0,
                  const std::vector<double>& h1, const std::vector<Line>& lines) {
    const std::size_t n = s.offsets.size();
    const glm::vec3 up(0, 1, 0);
    if (!c.markings || lines.empty()) return;
    const auto height = [&](const std::vector<double>& h, double off) {
        std::size_t k = 0;
        while (k + 2 < n && s.offsets[k + 1] < off) ++k;
        const double f = (off - s.offsets[k]) / (s.offsets[k + 1] - s.offsets[k]);
        return glm::mix(h[k], h[k + 1], std::clamp(f, 0.0, 1.0)) + kMarkLift;
    };
    for (const Line& l : lines) {
        c.m.surface = *l.surface;
        const double first = std::floor((s.s + t0) / l.period) * l.period - s.s;
        const double l0 = l.offset - kLineWidth * .5, l1 = l.offset + kLineWidth * .5;

        if (l.near) {
            if (l.near->roads.size()==1) {
                motorwayPaint(c,s,t0,t1,h0,h1,t0,t1,l0,l1);
                continue;
            }
            // A secondary road ends at the through axis. Its rounded
            // proximity cap must not erase the opposite edge stripe.
            // Find the actual crossing on each side before projecting.
            const auto occupied=[&](double t) {
                // The two stripes meet at their centreline intersection.
                // Clipping at the bare edge costs metres on a shallow fork.
                return l.near->blocked(s.at(t,l.offset),l.road,-.4,0.,true);
            };
            const int count=std::max(1,int(std::ceil(t1-t0)));
            double last=t0,start=t0;
            bool inside=occupied(t0);
            for (int i=1;i<=count;++i) {
                const double t=glm::mix(t0,t1,double(i)/count);
                const bool next=occupied(t);
                if (inside!=next) {
                    double a=last,b=t;
                    for (int step=0;step<6;++step) {
                        const double m=.5*(a+b);
                        if (occupied(m)==inside) a=m;
                        else b=m;
                    }
                    const double edge=.5*(a+b);
                    if (!inside && edge-start>.02) motorwayPaint(c,s,t0,t1,h0,h1,start,edge,l0,l1);
                    start=edge;
                }
                inside=next;
                last=t;
            }
            if (!inside && t1-start>.02) motorwayPaint(c,s,t0,t1,h0,h1,start,t1,l0,l1);
            continue;
        }
        const auto hidden = [&](double a, double b) {
            return c.hideLine && c.hideLine(s.at((a + b) * .5, l.offset));
        };
        if (s.median > 0. && l.period == l.dash) {
            // Keep the 1 m junction visibility samples, but project one continuous stripe per run.
            double start = t0;
            for (double d = first; d < t1; d += l.period) {
                const double a = std::max(t0, d), e = std::min(t1, d + l.period);
                if (e <= a || !hidden(a, e)) continue;
                if (a > start) motorwayPaint(c, s, t0, t1, h0, h1, start, a, l0, l1);
                start = e;
            }
            if (t1 > start) motorwayPaint(c, s, t0, t1, h0, h1, start, t1, l0, l1);
            continue;
        }
        for (double d = first; d < t1; d += l.period) {
            const double a = std::max(t0, d), e = std::min(t1, d + l.dash);
            if (e <= a) continue;
            const double fa = (a - t0) / (t1 - t0), fe = (e - t0) / (t1 - t0);
            const auto pt = [&](double t, double f, double off) {
                return c.local(s.at(t, off), glm::mix(height(h0, off), height(h1, off), f));
            };
            if (hidden(a, e)) continue;
            if (s.median > 0.) motorwayPaint(c, s, t0, t1, h0, h1, a, e, l0, l1);
            else c.quad(pt(a, fa, l0), pt(a, fa, l1), pt(e, fe, l1), pt(e, fe, l0), {0, 0}, {1, 0},
                   {1, 1}, {0, 1}, up);
        }
    }
}

}

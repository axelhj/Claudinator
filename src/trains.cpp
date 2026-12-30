#include "trains.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

Trains::Trains(const town::Railway& rail,const town::LocalRail* local) : rail_(rail) {
    std::size_t extra=0;
    if (local) for (const auto& line:local->lines) {
        auto& tt=local_.emplace_back();
        build(tt,line.route,1,true);
        // Three minute service on a single-direction circuit. The train
        // runs through the village and stops centred on the short platform.
        tt.count=std::max(1,int(std::round(tt.period/180.)));
        if (line.regional()) {
            tt.regional=&line;
            passingPaths(tt);
            if (!tt.bypass.empty()) tt.count*=2;
        }
        extra+=tt.count;
    }
    if (rail_.empty() || rail_.stations.empty()) {
        trains_.resize(extra);
        update(0.);
        return;
    }
    for (const int dir : {1, -1}) {
        auto& tt = table_[dir > 0 ? 0 : 1];
        build(tt,rail_,dir,false);
        int count = std::max(1, int(std::lround(tt.period / kHeadway)));
        while (count > 1) {
            bool safe = true;
            const double interval = tt.period / count;
            for (std::size_t k = 0; k + 1 < tt.arrive.size() && safe; ++k) {
                for (const double time : {tt.arrive[k], tt.leave[k]}) {
                    double speed;
                    int stopped;
                    const double a = arcOf(tt, dir, time, speed, stopped);
                    const double b = arcOf(tt, dir, std::fmod(time + interval, tt.period), speed, stopped);
                    if (rail_.wrap(dir * (b - a)) <= kLength + 55.0) safe = false;
                }
            }
            for (double time = 0.0; time < tt.period && safe; time += 1.0) {
                double speed;
                int stopped;
                const double a = arcOf(tt, dir, time, speed, stopped);
                const double b = arcOf(tt, dir, std::fmod(time + interval, tt.period), speed, stopped);
                if (rail_.wrap(dir * (b - a)) <= kLength + 55.0) safe = false;
            }
            if (safe) break;
            --count;
        }
        tt.count=count;
        count_[dir > 0 ? 0 : 1] = count;
    }
    trains_.resize(std::size_t(count_[0] + count_[1])+extra);
    update(0.0);
}

void Trains::build(Timetable& tt,const town::Railway& rail,int dir,bool local) {
    tt.rail=&rail;
    const std::size_t n = rail.pts.size();
    const double step = rail.step;
                                                                         
    std::vector<int> stopAt(n, -1);
    for (std::size_t k = 0; k < rail.stations.size(); ++k) {
        const double s = rail.wrap(rail.stations[k].s + (local ? 0. : dir*kLength*.5));
        stopAt[std::size_t(std::lround(s / step)) % n] = int(k);
    }
    std::size_t first = 0;                                                                        
    while (stopAt[first] < 0) ++first;
    tt.point.resize(n + 1), tt.v.assign(n + 1, 0.0), tt.station.assign(n + 1, -1);
    std::vector<double> most(n + 1);
    for (std::size_t k = 0; k <= n; ++k) {
        const std::size_t p = dir > 0 ? (first + k) % n : (first + n - k % n) % n;
        tt.point[k] = p;
        tt.station[k] = k < n ? stopAt[p] : stopAt[first];
        const glm::dvec2 a = rail.pts[(p + n - 3) % n], b = rail.pts[p], c = rail.pts[(p + 3) % n];
        const double turn = std::acos(std::clamp(glm::dot(glm::normalize(b - a), glm::normalize(c - b)), -1.0, 1.0));
        const double radius = 3.0 * step / std::max(turn, 1e-6);
        most[k] = tt.station[k] >= 0 ? 0.0 : std::min(local ? 33.33 : kTop, std::sqrt(kLateral * radius));
    }
    for (std::size_t k = 1; k <= n; ++k) tt.v[k] = std::min(most[k], std::sqrt(tt.v[k - 1] * tt.v[k - 1] + 2.0 * kAccel * step));
    for (std::size_t k = n; k-- > 0;) tt.v[k] = std::min({tt.v[k], most[k], std::sqrt(tt.v[k + 1] * tt.v[k + 1] + 2.0 * kBrake * step)});
    tt.arrive.assign(n + 1, 0.0), tt.leave.assign(n + 1, 0.0);
    for (std::size_t k = 0; k <= n; ++k) {
        if (k > 0) tt.arrive[k] = tt.leave[k - 1] + 2.0 * step / std::max(tt.v[k - 1] + tt.v[k], 0.05);
        tt.leave[k] = tt.arrive[k] + (tt.station[k] >= 0 && k < n ? kDwell : 0.0);
    }
    tt.period = tt.arrive[n];
}

double Trains::arcOf(const Timetable& tt, int dir, double tau, double& speed, int& stopped) const {
    const auto& rail=*tt.rail;
    const std::size_t n = rail.pts.size();
    const std::size_t k = std::size_t(std::upper_bound(tt.arrive.begin(), tt.arrive.end(), tau) - tt.arrive.begin()) - 1;
    double along = double(k) * rail.step;
    speed = 0.0, stopped = -1;
    if (tau < tt.leave[k]) {
        stopped = tt.station[k];
    } else if (k < n) {                                                                     
        const double t = tau - tt.leave[k], v0 = tt.v[k], v1 = tt.v[k + 1];
        const double a = (v1 * v1 - v0 * v0) / (2.0 * rail.step);
        along += std::min(rail.step, v0 * t + 0.5 * a * t * t);
        speed = std::max(0.0, v0 + a * t);
    }
    return rail.wrap(double(tt.point[0]) * rail.step + dir * along);
}

// Every fifth halt is served by both local and limited-stop trains.
// Over each skipped stop's braking and departure approaches, match the
// all-stops timetable at both ends. The velocity is a positive cubic
// whose integral is exactly the track distance, so a through unit
// cannot catch the stopping service ahead on the common line.
void Trains::passingPaths(Timetable& tt) {
    const auto& rail=*tt.rail;
    const auto half=std::size_t(std::ceil(1900./rail.step));
    for (std::size_t k=half;k+half<tt.point.size();++k) {
        if (tt.station[k]<0 || tt.station[k]%5==0) continue;
        const auto a=k-half,b=k+half;
        const double begin=tt.arrive[a],end=tt.arrive[b],v0=tt.v[a],v1=tt.v[b];
        const double minimum=4.*half*rail.step/(end-begin)-.5*(v0+v1);
        if (minimum<1. || minimum>std::min(v0,v1)) continue;
        tt.bypass.push_back({begin,end,tt.point[a]*rail.step,v0,v1,minimum});
    }
}

double Trains::localArc(const Timetable& tt,Train& t,double phase,bool limited) const {
    t.through=false;
    if (limited) {
        const auto it=std::lower_bound(tt.bypass.begin(),tt.bypass.end(),phase,
            [](const Passage& pass,double time) { return pass.end<time; });
        if (it!=tt.bypass.end() && phase>=it->begin) {
            const double duration=it->end-it->begin;
            const double u=(phase-it->begin)/duration,v=1.-u;
            const double a=it->entry-it->minimum,b=it->exit-it->minimum;
            t.through=true;
            t.stopped=-1;
            t.speed=it->minimum+a*v*v*v+b*u*u*u;
            const double along=duration*(it->minimum*u+.25*(a*(1.-v*v*v*v)+b*u*u*u*u));
            return tt.rail->wrap(it->s+along);
        }
    }
    return arcOf(tt,1,phase,t.speed,t.stopped);
}

Trains::Rider Trains::rider(int train) const {
    const auto& t=trains_[std::size_t(train)];
    const auto& rail=route(t);
    const double s=t.head-t.dir*t.length()*.5;
    bool limited=false;
    if (t.line>=0 && !local_[t.line].bypass.empty()) {
        int begin=count_[0]+count_[1];
        for (int i=0;i<t.line;++i) begin+=local_[i].count;
        limited=(train-begin)%2!=0;
    }
    return {rail.at(s),rail.dir(s)*double(t.dir),t.line>=0,limited};
}

// Project onto the same physical track in the new window. Routes are
// resampled when a distant terminus is added or removed. Invert the
// timetable, including station bypasses, and rephase the whole service
// together so the following train still has a full headway.
int Trains::resume(const Rider& from,double time) {
    double best=35.,target=0.;
    int selected=-1,dir=1;
    Timetable* match=nullptr;
    auto visit=[&](Timetable& tt,int first,int travel) {
        if (!tt.count || !tt.rail) return;
        const auto& rail=*tt.rail;
        const double s=rail.arcNear(from.centre,best);
        if (s<0. || glm::dot(rail.dir(s),from.forward)*travel<.96) return;
        best=glm::distance(rail.at(s),from.centre);
        match=&tt;
        dir=travel;
        selected=first;
        target=rail.wrap((s-tt.point[0]*rail.step)*dir+(from.local ? 0. : kLength*.5));
    };
    if (from.local) {
        int first=count_[0]+count_[1];
        for (auto& tt:local_) {
            visit(tt,first,1);
            first+=tt.count;
        }
    } else {
        visit(table_[0],0,1);
        visit(table_[1],count_[0],-1);
    }
    if (!match) return -1;
    auto& tt=*match;
    const bool limited=from.limited && !tt.bypass.empty();
    Train train;
    double lo=0.,hi=tt.period;
    for (int i=0;i<48;++i) {
        const double mid=(lo+hi)*.5;
        const double at=from.local ? localArc(tt,train,mid,limited)
                                    : arcOf(tt,dir,mid,train.speed,train.stopped);
        const double s=tt.rail->wrap((at-tt.point[0]*tt.rail->step)*dir);
        if (s<target) lo=mid;
        else hi=mid;
    }
    tt.phase=lo-std::fmod(time,tt.period)-(limited ? tt.period/tt.count : 0.);
    update(time);
    return selected+int(limited);
}

void Trains::update(double time) {
    std::size_t i = 0;
    for (const int dir : {1, -1}) {
        const int d = dir > 0 ? 0 : 1;
        const Timetable& tt = table_[d];
        for (int j = 0; j < count_[d]; ++j, ++i) {
            Train& t = trains_[i];
            t.dir = dir;
            const double tau = std::fmod(time + tt.phase + double(j) * tt.period / count_[d], tt.period);
            t.head = arcOf(tt, dir, tau < 0.0 ? tau + tt.period : tau, t.speed, t.stopped);
        }
    }
    for (std::size_t line=0;line<local_.size();++line) {
        const auto& tt=local_[line];
        for (int j=0;j<tt.count;++j) {
            Train& t=trains_[i++];
            t.line=int(line);
            const double tau=std::fmod(time+tt.phase+double(j)*tt.period/tt.count,tt.period);
            const double mid=localArc(tt,t,tau<0. ? tau+tt.period : tau,tt.regional && (j&1));
            t.head=tt.rail->wrap(mid+t.length()*.5);
        }
    }
}

                                                                                            
glm::dvec3 Trains::trackAt(double s,const Train& t) const {
    auto p=route(t).track(s,t.line<0 ? t.dir : 0);
    if (t.through) p+=route(t).normal(s)*local_[t.line].regional->offset(s);
    return {p.x, route(t).heightAt(s) + kRailTop, p.y};
}

Trains::Pose Trains::car(const Train& t, int c) const {
    const double mid = t.head - t.dir * (c * double(gen::kCarLength + gen::kCarGap) + gen::kCarLength * 0.5);
    const glm::dvec3 f = trackAt(mid + t.dir * gen::kBogie, t), r = trackAt(mid - t.dir * gen::kBogie, t);
    Pose p;
    p.pos = (f + r) * 0.5;
    glm::vec3 fwd = glm::normalize(glm::vec3(f - r));
    glm::vec3 left = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), fwd));
    const glm::vec3 up = glm::cross(fwd, left);
    if (c == t.cars() - 1) fwd = -fwd, left = -left;
    p.rot = glm::mat3(left, up, fwd);
    return p;
}

void Trains::draws(glm::dvec3 near, double reach, std::vector<TrainDraw>& out, int cockpit) const {
    for (const Train& t : trains_) {
        const glm::dvec2 mid = route(t).at(t.head - t.dir * t.length() * 0.5);
        if (glm::length(mid - glm::dvec2(near.x, near.z)) > reach + t.length()) continue;
        TrainDraw d;
        d.local=t.line>=0;
        d.cockpit = cockpit >= 0 && &t == &trains_[std::size_t(cockpit)];
        for (int c = 0; c < t.cars(); ++c) {
            const Pose p = car(t, c);
            if (c == 0) d.origin = p.pos;
            const auto head=t.head-t.dir*c*double(gen::kCarLength+gen::kCarGap);
            const auto tunnel=[&](double offset) {
                const auto s=route(t).wrap(head-t.dir*offset);
                const auto i=std::min(route(t).pts.size()-1,std::size_t(s/route(t).step));
                return !route(t).tunnel.empty() && (route(t).tunnel[i] || route(t).tunnel[route(t).next(i)]);
            };
            d.underground[c]=!d.cockpit && tunnel(0.) && tunnel(.5*gen::kCarLength) && tunnel(gen::kCarLength);
            glm::mat4 m(p.rot);
            m[3] = glm::vec4(glm::vec3(p.pos - d.origin), 1.0f);
            d.joints[std::size_t(c)] = m;
        }
        out.push_back(d);
    }
}

float Trains::platformSide(const Train& t,const Pose& car) const {
    // The local train runs down the centre of one track, with the
    // platform on the village side. The trailing cab faces backwards.
    const auto& rail=route(t);
    const int side=t.line<0 ? t.dir : t.stopped>=0 ? rail.stations[t.stopped].side : 1;
    const auto out=rail.normal(t.head)*double(side);
    return glm::dot(glm::dvec2(car.rot[0].x,car.rot[0].z),out)>=0. ? 1.f : -1.f;
}

std::optional<std::pair<int, glm::vec3>> Trains::doorNear(glm::vec3 feet, float reach) const {
    std::optional<std::pair<int, glm::vec3>> best;
    float bestD = reach;
    for (std::size_t i = 0; i < trains_.size(); ++i) {
        const Train& t = trains_[i];
        if (t.stopped < 0) continue;
        if (glm::length(route(t).at(t.head) - glm::dvec2(feet.x, feet.z)) > t.length() + 50.0) continue;
        for (int c = 0; c < t.cars(); ++c) {
            const Pose p = car(t, c);
            for (const float z : {-gen::kDoorZ, t.line<0 ? gen::kDoorZ : gen::kLocalCabDoor}) {
                                                                                                        
                const glm::vec3 side = glm::normalize(glm::vec3(p.rot[0]));
                const glm::vec3 base=glm::vec3(p.pos)+p.rot*glm::vec3(0,0,z);
                const float s=platformSide(t,p);
                const glm::vec3 foot = base + side * (s * (gen::kCarHalfWidth + 0.6f)) + glm::vec3(0.0f, 0.6f, 0.0f);
                const float d = glm::length(foot - feet);
                if (d < bestD) bestD = d, best = std::pair{int(i), foot};
            }
        }
    }
    return best;
}

glm::vec3 Trains::door(int train) const {
    const Train& t = trains_[std::size_t(train)];
    const Pose p = car(t, 0);
    const glm::vec3 side = glm::normalize(glm::vec3(p.rot[0]));
    const glm::vec3 base = glm::vec3(p.pos) + p.rot * glm::vec3(0.0f, 0.0f, t.line<0 ? gen::kDoorZ : -gen::kDoorZ);
    const float s=platformSide(t,p);
    return base + side * (s * (gen::kCarHalfWidth + 0.6f)) + glm::vec3(0.0f, 0.6f, 0.0f);
}

std::optional<glm::vec3> Trains::hit(glm::vec3 p, float margin) const {
    for (const Train& t : trains_) {
        if (t.speed < 1.0) continue;
        if (glm::length(route(t).at(t.head - t.dir * t.length() * 0.5) - glm::dvec2(p.x, p.z)) > t.length() * 0.5 + 30.0) continue;
        for (int c = 0; c < t.cars(); ++c) {
            const Pose q = car(t, c);
            const glm::vec3 l = glm::transpose(q.rot) * (p - glm::vec3(q.pos));
            if (std::abs(l.x) < gen::kCarHalfWidth + margin && l.y > -0.5f && l.y < 4.2f && std::abs(l.z) < gen::kCarLength * 0.5f + margin)
                return glm::vec3(q.rot[2]) * float(t.speed * (c == t.cars() - 1 ? -1.0 : 1.0));
        }
    }
    return std::nullopt;
}

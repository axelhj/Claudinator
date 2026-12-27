#pragma once
#include "camera.hpp"
#include "traffic/lanes.hpp"
#include <algorithm>
#include <deque>
#include <queue>
#include <cmath>
#include <limits>
#include <unordered_map>

class RoadDemo {
    traffic::Lanes graph_;
    std::deque<int> path_;
    std::vector<unsigned> visits_;
    std::vector<int> targets_;
    double s_=0.,speed_=0.,distance_=0.;
    std::size_t next_=0;
    int previous_=-1, speedSteps_=0;
    double multiplier_=1.;
    const traffic::Lane& lane(int i) const { return graph_.lanes[i]; }

    // Route to successive towns with the same directed turns, bridges and
    // ramp restrictions used by traffic. Prefer roads we have not toured.
    void extend() {
        const int from=path_.back();
        if(!targets_.empty()) {
            const int goal=targets_[next_++%targets_.size()];
            const auto target=lane(goal).pts.back();
            std::vector<double> cost(visits_.size(),1e30);
            std::vector<int> parent(visits_.size(),-1);
            using Item=std::pair<double,int>;
            std::priority_queue<Item,std::vector<Item>,std::greater<Item>> q;
            const auto estimate=[&](int i){ return glm::distance(lane(i).pts.back(),target)/45.; };
            cost[from]=0.;
            q.emplace(estimate(from),from);
            int best=from;
            while(!q.empty()) {
                const auto [f,i]=q.top(); q.pop();
                if(f>cost[i]+estimate(i)+1.e-6) continue;
                if(!lane(i).link && estimate(i)<estimate(best)) best=i;
                if(i==goal || estimate(best)<1.) break;
                for(int j:lane(i).next) {
                    const auto& l=lane(j);
                    const double time=l.length()/std::min(45.,double(l.speed)*1.85);
                    const double d=cost[i]+.05+time*(1.+.16*std::min(4u,visits_[j]));
                    if(d>=cost[j]) continue;
                    parent[j]=i; cost[j]=d;
                    q.emplace(d+estimate(j),j);
                }
            }
            std::vector<int> steps;
            for(int i=best;i!=from;i=parent[i]) steps.push_back(i);
            path_.insert(path_.end(),steps.rbegin(),steps.rend());
            if(!steps.empty()) return;
        }
        const auto& exits=lane(from).next;
        if(!exits.empty()) path_.push_back(*std::min_element(exits.begin(),exits.end(),
            [&](int a,int b){return visits_[a]<visits_[b];}));
    }

    struct Sample { int id; double s; glm::dvec2 p; };
    Sample ahead(double delta) {
        double at=s_+delta;
        std::size_t j=0;
        for(int k=0;k<64;++k) {
            const double len=lane(path_[j]).length();
            if(at<=len) break;
            if(j+1==path_.size()) extend();
            if(j+1==path_.size()) { at=len; break; }
            at-=len;
            ++j;
        }
        const int id=path_[j];
        return {id,at,lane(id).point(at)};
    }
    double height(Sample a) const {
        const auto y=[&](int i,glm::dvec2 q) { return graph_.height(i,q).value_or(0.); };
        const auto& l=lane(a.id);
        if(!l.link || l.next.empty()) return y(a.id,a.p);
        int before=previous_;
        for(const int i:path_) {
            if(i==a.id) break;
            before=i;
        }
        if(before<0) return y(a.id,a.p);
        return glm::mix(y(before,l.pts.front()),y(l.next.front(),l.pts.back()),a.s/std::max(.001,l.length()));
    }
    void travel(double metres) {
        // At extreme rates a single frame can cross the same directed lane
        // repeatedly. Skip whole laps without subtracting tiny lengths from
        // an enormous number or leaving a backlog for the next frame.
        std::unordered_map<int,double> seen;
        double crossed=0.;
        const double end=s_+metres;
        s_=end;
        while(s_>=lane(path_.front()).length()) {
            if(path_.size()==1) extend();
            const int id=path_.front();
            const double length=lane(id).length();
            if(path_.size()==1) { s_=length; break; }
            previous_=id;
            ++visits_[id];
            crossed+=length;
            s_-=length;
            path_.pop_front();
            if(metres<1000.) continue;
            const auto [it,first]=seen.emplace(path_.front(),crossed);
            if(first) continue;
            const double lap=crossed-it->second;
            if(lap<=0.) { s_=0.; break; }
            if(s_>=lap) {
                s_=std::fmod(std::fmod(end,lap)-std::fmod(crossed,lap)+lap,lap);
                metres=0.;
            }
        }
    }

public:
    explicit RoadDemo(const town::Plan& plan,glm::dvec2 at):graph_(traffic::buildLanes(plan)),visits_(graph_.lanes.size()) {
        restart(at);
    }
    void restart(glm::dvec2 at) {
        const auto& plan=*graph_.plan;
        path_.clear();
        targets_.clear();
        next_=0;
        previous_=-1;
        s_=speed_=distance_=0.;
        int start=graph_.nearest(at,{},500.,s_);
        if(start<0) {
            double best=1.e30;
            for(int i=0;i<int(graph_.lanes.size());++i) if(!lane(i).link && !lane(i).next.empty()) {
                for(std::size_t j=1;j<lane(i).pts.size();++j) {
                    const auto a=lane(i).pts[j-1],b=lane(i).pts[j],p=town::closestOnSegment(at,a,b);
                    const double d=glm::distance(at,p);
                    if(d<best) best=d,start=i,s_=lane(i).at[j-1]+glm::distance(a,p);
                }
            }
        }
        if(start<0) return;
        path_.push_back(start);
        std::vector<std::pair<double,int>> order;
        for(const auto& place:plan.towns()) {
            double s=0.;
            const int target=graph_.nearest(place.centre,{},512.,s);
            if(target<0 || target==start) continue;
            const double d=glm::distance(at,place.centre);
            if(d>500.) order.emplace_back(d,target);
        }
        std::sort(order.begin(),order.end());
        for(auto pair:order) targets_.push_back(pair.second);
    }
    static constexpr double kEyeHeight=3.38;
    double distance() const { return distance_; }
    double speed() const { return speed_*multiplier_; }
    double multiplier() const { return multiplier_; }
    void changeSpeed(int direction) {
        // Integer steps make + and - exact inverses, even after long holds.
        const int steps=speedSteps_+direction;
        const double factor=std::exp2(steps*.25);
        if(!std::isnormal(factor) || factor>std::numeric_limits<double>::max()/44.) return;
        speedSteps_=steps;
        multiplier_=factor;
    }
    bool ready() const { return !path_.empty(); }
    static double cruising(const traffic::Lane& l,double s) {
        if(l.link) return std::min(34.,l.speed*1.65);
        if(l.length()>950. && s>130. && l.length()-s>130. &&
           glm::dot(l.dir(s-95.),l.dir(s+95.))>.994) return 9.;
        return std::clamp(l.speed*2.15,15.,44.);
    }
    void advance(Camera& camera,double dt) {
        if(!ready()) return;
        dt=std::clamp(dt,0.,.1);
        const auto here=ahead(0.);
        double wish=cruising(lane(here.id),here.s);
        const auto tangent=lane(here.id).dir(here.s);
        for(double dist:{4.,10.,20.,38.,65.,95.}) {
            const auto a=ahead(dist);
            const auto& l=lane(a.id);
            const double turn=std::acos(std::clamp(glm::dot(tangent,l.dir(a.s)),-1.,1.));
            const double curve=std::sqrt(6.*dist/std::max(.001,turn));
            const double limit=std::min(curve,cruising(l,a.s));
            wish=std::min(wish,std::sqrt(limit*limit+14.*std::max(0.,dist-6.)));
        }
        speed_+=std::clamp(wish-speed_,-10.*dt,5.*dt);
        const double step=dt*speed();
        travel(step);
        distance_=std::min(std::numeric_limits<double>::max(),distance_+step);
        // Keep the aim local even when a frame covers several junctions.
        const double follow=dt*multiplier_;
        const auto eye=ahead(0.),near=ahead(3.+speed_*.14),far=ahead(6.+speed_*.42);
        const double y=std::max(height(eye)+kEyeHeight,graph_.plan->island().ground(eye.p)+kEyeHeight-.23);
        const auto target=glm::mix(near.p,far.p,.42);
        const double lookY=glm::mix(height(near),height(far),.42)+kEyeHeight-.22;
        const bool start=distance_==0.;
        camera.place({eye.p.x,y,eye.p.y});
        const float yaw=camera.yaw,pitch=camera.pitch;
        camera.lookAt({target.x,lookY,target.y});
        if(!start) {
            camera.yaw=yaw+std::remainder(camera.yaw-yaw,6.2831853f)*float(1.-std::exp(-follow*12.));
            camera.pitch=glm::mix(pitch,camera.pitch,float(1.-std::exp(-follow*6.)));
        }
    }
};

#pragma once

#include "province.hpp"

#include <algorithm>
#include <numeric>

namespace town::province {

struct Terminal {
    Point at;
    bool edge=false,fast=false;
    int population=0;
    Point inward{};
    bool branch=false;
};

// The atlas and the detailed survey use the same highway-first tree.
// A blocked crossing leaves its two components free to try the next link.
template<class Connect>
void linkRoutes(const std::vector<Terminal>& stops,Connect connect) {
    struct Edge { int a,b; double distance; };
    const int size=int(stops.size());
    std::vector<int> parent(size);
    std::iota(parent.begin(),parent.end(),0);
    const auto root=[&](int i) {
        while (i!=parent[i]) i=parent[i];
        return i;
    };
    std::vector<Edge> edges;
    for (int i=0;i<size;++i) for (int j=i+1;j<size;++j) {
        const auto d=glm::distance(stops[i].at,stops[j].at);
        if (d<.01) parent[root(i)]=root(j);
        else edges.push_back({i,j,d});
    }
    std::stable_sort(edges.begin(),edges.end(),[](auto a,auto b){return a.distance<b.distance;});
    std::vector<std::vector<int>> arms(size);
    std::vector<Edge> links;
    const auto join=[&](int i,int j,double d,bool fast) {
        if (!connect(i,j,fast)) return false;
        arms[i].push_back(j);
        arms[j].push_back(i);
        links.push_back({i,j,d});
        parent[root(i)]=root(j);
        return true;
    };
    for (bool trunk:{true,false}) for (auto [i,j,d]:edges) {
        if (root(i)==root(j)) continue;
        const bool fast=stops[i].fast && stops[j].fast;
        if (fast!=trunk) continue;
        join(i,j,d,fast);
    }
    // A minimum spanning tree leaves entire valleys with no public
    // road for local lanes to meet. Close a few of the largest gaps
    // between villages, leaving room for the original access street.
    const auto room=[&](int i,int j) {
        if (stops[i].edge || arms[i].empty() || arms[i].size()>=3) return false;
        const auto dir=glm::normalize(stops[j].at-stops[i].at);
        for (int q:arms[i])
            if (glm::dot(dir,glm::normalize(stops[q].at-stops[i].at))>.69) return false;
        return true;
    };
    int routes=0;
    for (auto [i,j,d]:edges) {
        if (routes>=2 || d>112000.) break;
        if (d<20000. || root(i)!=root(j) || !room(i,j) || !room(j,i)) continue;
        const auto mid=.5*(stops[i].at+stops[j].at);
        bool empty=true;
        for (const auto& link:links) {
            const auto p=stops[link.a].at,delta=stops[link.b].at-p;
            const double t=glm::clamp(glm::dot(mid-p,delta)/glm::dot(delta,delta),0.,1.);
            if (glm::distance(mid,p+t*delta)<14500.) { empty=false; break; }
        }
        if (empty && join(i,j,d,false)) ++routes;
    }
}

inline double railStopRank(Point at,int population,Point a,Point b,Point middle) {
    return glm::distance(at,a)+glm::distance(at,b)+glm::distance(at,middle)*.12+
           (population>=3000 ? 29500. : 0.);
}

}

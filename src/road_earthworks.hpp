#pragma once

// Included privately by grade.cpp, beside the lazy road cut builder.
// A pass needs an earth bench on the valley side of the cutting as well.
// Let the hillside continue below the road, taper the downhill shoulder
// back into the natural slope and keep the first pier clear of the bank.
class PassShelf {
    using Point=glm::dvec2;
    struct Bench {
        Point start,axis;
        double length,level,rise;
    };
    static constexpr double reach=24.;
    static grid::CellCoord bucket(Point p) {
        return {int(std::floor(p.x/32.)),int(std::floor(p.y/32.))};
    }
    std::vector<Bench> benches_;
    std::unordered_map<std::uint64_t,std::vector<std::uint32_t>> index_;
public:
    void add(Point start,Point end,double from,double to) {
        const double length=glm::distance(start,end);
        if (length<1.e-6) return;
        const auto id=std::uint32_t(benches_.size());
        benches_.push_back({start,(end-start)/length,length,from,(to-from)/length});
        const auto lo=bucket(glm::min(start,end)-29.),hi=bucket(glm::max(start,end)+29.);
        for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x)
            index_[grid::key({x,z})].push_back(id);
    }

    double apply(Point p,double terrain) const {
        const auto it=index_.find(grid::key(bucket(p)));
        if (it==index_.end()) return terrain;
        double ground=terrain;
        for (auto id:it->second) {
            const auto& bench=benches_[id];
            const auto d=p-bench.start;
            const double s=glm::dot(d,bench.axis);
            const double along=std::clamp(s,0.,bench.length);
            const double past=std::abs(s-along);
            if (past>15.) continue;
            const double lateral=std::abs(d.x*bench.axis.y-d.y*bench.axis.x);
            if (lateral>reach) continue;
            // Keep the entire coarsest 8 m terrain quad under the two
            // wheel tracks supported. The exposed face may be much
            // steeper than a normal embankment in a near-vertical cut.
            const double side=std::max(0.,lateral-8.);
            const double level=bench.level+bench.rise*along-.95-past*1.27-side*.89;
            if (level<=ground) continue;
            const double weight=(1.-glm::smoothstep(4.,15.,past))*(1.-glm::smoothstep(10.,reach,lateral));
            ground=std::max(ground,glm::mix(terrain,level,weight));
        }
        return ground;
    }
};

// A 100 m deep motorway cutting can still be 80 m below the hillside
// at the usual 64 m limit. Keep the pavement bench and extend its banks
// into the original hillside, matching its slope at the outer edge.
class HighwayBank {
    using Point=glm::dvec2;
    struct Segment {
        Point a,axis;
        double inverse,height,rise;
    };
    struct Group {
        Point lo,hi;
        double lowest;
        std::size_t first,last;
    };
    std::vector<Segment> segments_;
    std::vector<Group> groups_;
    double width_=0.,slope_=0.;
public:
    static constexpr double reach=192.;

    void build(const terrain::Cut& cut) {
        if (cut.pts.empty()) return;
        width_=cut.widths.front();
        slope_=1./cut.batter;
        segments_.reserve(cut.pts.size());
        for (std::size_t i=1;i<cut.pts.size();++i) {
            const auto a=cut.pts[i-1],b=cut.pts[i],d=b-a;
            const double h=cut.floor[i-1],end=cut.floor[i];
            if (!std::isfinite(h) || !std::isfinite(end) || a==b) continue;
            const auto id=segments_.size();
            segments_.push_back({a,d,1./glm::dot(d,d),h,end-h});
            if (id%8==0) groups_.push_back({a,a,h,id,id});
            auto& g=groups_.back();
            g.lo=glm::min(g.lo,glm::min(a,b));
            g.hi=glm::max(g.hi,glm::max(a,b));
            g.lowest=std::min({g.lowest,h,end});
            g.last=id+1;
        }
    }

    double apply(Point p,double natural,double ceiling) const {
        for (const auto& g:groups_) {
            const auto box=glm::max(g.lo-p,p-g.hi);
            const auto least=std::max(box.x,box.y);
            if (least>=reach || g.lowest+std::max(0.,least-width_)*slope_>=std::min(natural,ceiling)) continue;
            for (auto k=g.first;k<g.last;++k) {
                const auto& s=segments_[k];
                const auto v=p-s.a;
                const auto t=std::clamp(glm::dot(v,s.axis)*s.inverse,0.,1.);
                const auto d=v-s.axis*t;
                const auto distance=glm::length(d);
                if (distance>=reach) continue;
                const auto h=s.height+s.rise*t+std::max(0.,distance-width_)*slope_;
                if (h>=natural || h>=ceiling) continue;
                const auto blend=glm::smoothstep(40.,reach,distance);
                ceiling=std::min(ceiling,glm::mix(h,natural,blend));
            }
        }
        return ceiling;
    }
};

struct CutRun {
    std::shared_ptr<const Road> source;
    std::vector<glm::dvec2> decks;
    std::size_t first, endIndex;
    double startArc;
    std::once_flag ready;
    terrain::Cut cuts;
    std::unique_ptr<PassShelf> shelf;
    std::unique_ptr<HighwayBank> bank;

    void build(const terrain::Island& land);
};

struct RoadEarthworks {
    terrain::Island ground;
    std::unordered_map<std::uint64_t, std::vector<std::shared_ptr<CutRun>>> byCell;

    double apply(glm::dvec2 p, double height) const {
        const auto it = byCell.find(grid::key(grid::cellAt(p.x, p.y)));
        if (it == byCell.end()) return height;
        // Combine all fills before cutting any road. In a returning
        // hairpin the lower carriageway must always keep its headroom.
        double ceiling=std::numeric_limits<double>::infinity(),raised=height;
        for (const auto& run : it->second) {
            std::call_once(run->ready, [&] { run->build(ground); });
            if (run->shelf) raised=std::max(raised,run->shelf->apply(p,height));
            ceiling=run->bank ? run->bank->apply(p,height,ceiling) : run->cuts.apply(p,ceiling);
        }
        return std::min(raised,ceiling);
    }
};

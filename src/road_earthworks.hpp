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

struct CutRun {
    std::shared_ptr<const Road> source;
    std::vector<glm::dvec2> decks;
    std::size_t first, endIndex;
    double startArc;
    std::once_flag ready;
    terrain::Cut cuts;
    std::unique_ptr<PassShelf> shelf;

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
            ceiling=run->cuts.apply(p,ceiling);
        }
        return std::min(raised,ceiling);
    }
};

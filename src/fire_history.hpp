#pragma once

#include "save_data.hpp"
#include "regions.hpp"

#include <chrono>
#include <future>
#include <map>

namespace phys { class Fences; }

namespace fire {

class History {
public:
    static constexpr std::size_t kMemory=500u<<20;
    static constexpr double kRange=50'000'000.,kDetail=1'000'000.,kPeriod=60.;
    struct Report {
        std::size_t cells{},bytes{},processed{},discarded{},spots{},detailed{};
        unsigned cycles{};
        double seconds{};
        bool limited=false;
    };
    explicit History(const town::RegionFrame& frame,const town::Plan* plan=nullptr);
    void resume(std::vector<saves::Patch> patches);
    static bool recover(const town::RegionFrame& frame,unsigned id,saves::Region& region,
                        std::vector<saves::Cell>& cells,double until,const town::Plan* plan=nullptr);
    void relocate(const town::Plan& plan);
    void restore(std::vector<saves::Stand> stands);
    void tick(double dt,glm::dvec2 focus,Scene& scene,phys::Fences* fences=nullptr,bool defer=false);
    bool busy() const;
    bool finish(Scene& scene,phys::Fences* fences=nullptr);
    void capture(saves::Snapshot& snapshot,Scene& scene);
    void saved(bool success);
    Report report() const;
    std::vector<grid::CellCoord> activeCells() const;
    static double distance(const town::RegionFrame& current,glm::dvec2 focus,
                           unsigned region,grid::CellCoord cell);

private:
    using Key=std::pair<unsigned,std::uint64_t>;
    using Roots=std::shared_ptr<const std::vector<Trunk>>;
    using Clock=std::chrono::steady_clock;
    struct Page {
        saves::Cell state;
        std::vector<Building> houses;
        std::vector<Ember> embers;
        std::vector<saves::BurningPanel> panels;
        double time{};
        bool settled() const { return houses.empty() && embers.empty() && panels.empty(); }
        std::size_t bytes() const;
    };
    using Ref=std::shared_ptr<const Page>;
    using Group=std::map<std::uint64_t,std::shared_ptr<Page>>;
    static Group index(saves::Region& region,std::vector<saves::Cell>& cells);
    using Index=std::map<Key,Ref>;
    using Stands=std::map<Key,Roots>;
    using Regions=std::vector<std::shared_ptr<const town::Plan>>;
    struct Remote {
        double clock{};
        std::uint64_t layout{};
        battle::CampaignState battles;
        bool dirty=false,writing=false;
    };
    struct Step {
        Key key;
        Ref before;
        std::shared_ptr<Page> after;
        std::vector<Ember> spots;
        std::vector<Building> ignitions{};
        std::vector<saves::BurningPanel> panels{};
        bool changed=false;
    };
    struct Batch {
        std::vector<Step> steps;
        Stands generated;
        Key cursor{};
        Report stats;
    };
    struct Work {
        Index pages;
        Stands roots;
        const town::Plan* plan;
        town::RegionFrame frame;
        std::array<double,town::kRegionCount> now;
        glm::dvec2 focus;
        Key cursor;
        bool summer;
        std::size_t room;
        Clock::time_point end{};
        Batch result;
        std::map<Key,Neighbours> neighbours{};
        Stands* ahead=nullptr;
        std::shared_ptr<Regions> regions{};
        const town::Plan* sourceFor(unsigned id,grid::CellCoord cell,double margin=grid::kCellSize);
        void warmStands();
        Batch run();
        bool advance(const Key& key,const Ref& page,bool detailed);
        bool trees(Step& step,double now,bool detailed);
        void cookoff(Step& step,glm::dvec3 at,double when);
        bool yieldPage() const;
        Roots stand(unsigned region,grid::CellCoord c,const town::Plan* source);
    };

    const town::Plan* plan_;
    town::RegionFrame frame_;
    std::array<Remote,town::kRegionCount> remote_{};
    std::size_t bytes_=0;
    Index pages_;
    Stands roots_;
    glm::dvec2 focus_{};
    double elapsed_=0.,sync_=0.;
    Key cursor_{};
    Report stats_{};
    std::shared_ptr<Regions> regions_=std::make_shared<Regions>();
    std::future<Batch> running_;

    void set(Key key,Ref page);
    void remember(Key key,Roots roots);
    void prune();
    bool close(grid::CellCoord c,const Scene& scene) const;
    void wake(Key key,Scene& scene,phys::Fences* fences);
    void sync(Scene& scene,phys::Fences* fences);
    void merge(Batch batch,Scene* scene);
    void distribute(const std::vector<Step>& steps,Scene* scene);
    void advanceForests(Work& pass,double from,double until);
    bool advanceFront(const town::Plan& plan,const Index& active,double from,double until);
};

}

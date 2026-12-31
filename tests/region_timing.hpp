#pragma once
#include "survey.hpp"
#include <future>
#include <chrono>
#include <doctest.h>
#include "plan.hpp"
#include "continent.hpp"
#include <cstdio>
#include <cstdlib>

TEST_CASE("regional planning: time detailed passes" * doctest::test_suite("benchmark")) {
    using namespace std::chrono;
    using namespace town::province;
    const auto start=startingWindow(town::planet(42)[0]);
    auto continent=std::make_shared<Continent>(start);
    for (const auto key:{start.province,Key(-13,15),Key(15,0)}) for (int neighbours:{0,2,10,15}) {
        auto frame=window(start,key);
        frame.neighbours=neighbours;
        town::Survey survey;
        survey.continent=continent;
        const auto before=steady_clock::now();
        auto launch=std::async(std::launch::async,[&]{return std::make_unique<town::Plan>(frame,nullptr,&survey);});
        auto last=before;
        std::array<double,10> times{};
        while (launch.wait_for(1ms)!=std::future_status::ready) {
            const auto now=steady_clock::now();
            times[int(survey.phase())]+=duration<double>(now-last).count();
            last=now;
        }
        auto plan=launch.get();
        const double total=duration<double>(steady_clock::now()-before).count();
        const auto size=town::province::last(frame)-first(frame)+1;
        std::printf("Window %d,%d x%d (%d cached) %zu roads %zu plots  %.3fs  coast %.3f roads %.3f "
                    "villages %.3f rail %.3f tracks %.3f parks %.3f water %.3f services %.3f stations %.3f\n",
                    key.x,key.y,size.x*size.y,continent->surveyed(),plan->roads().roads.size(),plan->plots().size(),
                    total,times[0],times[1],times[2],times[3],times[4],times[5],times[6],times[7],times[8]);
        std::fflush(stdout);
        CHECK(survey.phase()==town::Survey::Phase::Ready);
    }
}

TEST_CASE("regional planning: sample cold corners" * doctest::test_suite("benchmark")) {
    using namespace town::province;
    using namespace std::chrono;
    const auto* limit=std::getenv("TOWN_CORNER_SAMPLES");
    const int count=limit ? std::clamp(std::atoi(limit),1,256) : 12;
    std::vector<double> samples;
    int missing=0;
    for (int i=0;i<count;++i) {
        const auto seed=std::uint64_t(42+31*(i/4));
        const auto chart=town::planet(seed)[(i/4)%town::kRegionCount];
        const auto base=startingWindow(chart);
        const auto focus=centre(base.province)+Point(i&1 ? 1 : -1,i&2 ? 1 : -1)*(.5*span-2000.);
        const auto frame=around(base,focus);
        const auto started=steady_clock::now();
        const town::Plan plan(frame);
        const double seconds=duration<double>(steady_clock::now()-started).count();
        samples.push_back(seconds);
        missing+=plan.railway().empty();
        const auto& p=frame.province;
        std::printf("Corner seed %llu chart %u at %d,%d neighbours %d, %zu roads %zu plots "
                    "%zu tracks %zu airports %zu rail stops %.3fs\n",
                    static_cast<unsigned long long>(seed),frame.id,p.x,p.y,int(frame.neighbours),
                    plan.roads().roads.size(),plan.plots().size(),plan.tracks().size(),
                    plan.airfields().size(),plan.railway().stations.size(),seconds);
        std::fflush(stdout);
        CHECK_FALSE(plan.airfields().empty());
        CHECK_FALSE(plan.roads().roads.empty());
        CHECK_FALSE(plan.towns().empty());
        CHECK_FALSE(leaving(frame,focus));
    }
    std::sort(samples.begin(),samples.end());
    const auto slow=std::count_if(samples.begin(),samples.end(),[](double t){return t>2.;});
    std::printf("Cold corners %d, median %.3f, p95 %.3f, max %.3f, %td over 2s, %d without express stops\n",
                count,samples[count/2],samples[std::size_t(std::ceil(count*.95))-1],samples.back(),slow,missing);
}

TEST_CASE("regional planning: interrupt a full map survey" * doctest::test_suite("benchmark")) {
    using namespace town::province;
    using namespace std::chrono;
    using Phase=town::Survey::Phase;
    const auto frame=startingWindow(town::planet(197)[5]);
    for (auto target:{Phase::Tracks,Phase::Parks,Phase::Water,Phase::Services}) {
        town::Survey survey;
        const auto started=steady_clock::now();
        auto job=std::async(std::launch::async,[&] {
            try {
                const town::Plan plan(frame,nullptr,&survey);
                return false;
            } catch (const town::Survey::Aborted&) { return true; }
        });
        while (survey.phase()<target && job.wait_for(1ms)!=std::future_status::ready) {}
        const int delay=target==Phase::Parks ? 180 : target==Phase::Water ? 120 : 40;
        if (job.wait_for(milliseconds(delay))==std::future_status::ready) {
            MESSAGE("Survey complete before cancellation");
            continue;
        }
        const auto before=steady_clock::now();
        const auto phase=survey.phase();
        survey.cancel();
        CHECK(job.get());
        const auto elapsed=duration<double,std::milli>(steady_clock::now()-before).count();
        std::printf("Cancelled phase %d after %.1f ms in %.1f ms\n",int(phase),
                    duration<double,std::milli>(before-started).count(),elapsed);
        std::fflush(stdout);
    }
}

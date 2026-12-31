#pragma once
#include "survey.hpp"
#include <future>
#include <chrono>
#include <doctest.h>
#include "plan.hpp"
#include "continent.hpp"
#include <cstdio>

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

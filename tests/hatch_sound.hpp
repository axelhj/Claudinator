#pragma once

#include <doctest.h>
#include <algorithm>
#include <vector>

TEST_CASE("audio: bomb hatch has no sliding noise before the knock") {
    audio::BombHatch hatch(57);
    std::vector<float> out(audio::kRate*80/1000);
    hatch.render(out.data(),int(out.size()));
    CHECK(std::all_of(out.begin(),out.end(),[](float sample){return sample==0.f;}));
}

TEST_CASE("audio: bomb hatch seats then latches once and falls quiet") {
    const auto render=[] {
        audio::BombHatch hatch(57);
        std::vector<float> out(audio::kRate/2);
        hatch.render(out.data(),int(out.size()));
        CHECK(hatch.done());
        return out;
    };
    const auto clip=render();
    REQUIRE(clip==render());
    const auto power=[&](int start) {
        double sum=0.;
        for (int i=0;i<audio::kRate/100;++i) {
            const float s=clip[start*audio::kRate/1000+i];
            sum+=s*s;
        }
        return sum*100/audio::kRate;
    };
    CHECK(power(82)>.03);
    CHECK(power(119)>.01);
    CHECK(power(82)>4.*power(65));
    CHECK(power(375)==0.);
}

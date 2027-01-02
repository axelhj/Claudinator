#include "stream_fixture.hpp"
#include "flight_preview.hpp"
#include "tree_detail.hpp"
#include "resolution.hpp"

TEST_CASE("resolution: small frame steps, bounded floor and gradual restoration") {
    ResolutionScale scale;
    CHECK(scale.pixelFraction() == 1.f);
    for (int i = 0; i < 400; ++i) {
        const auto before = scale.pixelFraction();
        scale.sample(.02f);
        CHECK(scale.pixelFraction() <= before);
        CHECK(before - scale.pixelFraction() < .0012f);
    }
    CHECK(scale.pixelFraction() == .7f);
    CHECK(scale.dimension(1920) == 1607);
    CHECK(scale.dimension(1080) == 904);
    CHECK(scale.dimension(1) == 1);
    for (unsigned w : {1280u, 1425u, 1920u, 2560u, 3840u}) {
        const auto h = w * 9 / 16;
        const double ratio = double(scale.dimension(w) * scale.dimension(h)) / (w * h);
        CHECK(ratio >= .7);
        CHECK(ratio < .703);
    }
    for (int i = 0; i < 1800; ++i) {
        const float before = scale.pixelFraction();
        scale.sample(.008f);
        CHECK(scale.pixelFraction() >= before);
        CHECK(scale.pixelFraction() - before < .0003f);
    }
    CHECK(scale.pixelFraction() == 1.f);
}

TEST_CASE("resolution: a jump to 100 FPS eases out and then holds") {
    ResolutionScale scale;
    for (int i = 0; i < 100; ++i) scale.sample(.02f);
    const auto slow = scale.pixelFraction();
    REQUIRE(slow < .95f);
    scale.sample(.01f);
    CHECK(scale.pixelFraction() < slow);
    for (int i = 0; i < 250; ++i) scale.sample(.01f);
    const float steady = scale.pixelFraction();
    CHECK(steady > slow - .04f);
    for (int i = 0; i < 500; ++i) scale.sample(i % 2 ? .009f : .011f);
    CHECK(scale.pixelFraction() == steady);
}

TEST_CASE("resolution: display wait, invalid samples and pauses do not sacrifice detail") {
    ResolutionScale scale;
    scale.sample(-1);
    scale.sample(2.f);
    scale.sample(std::nanf(""));
    for (int i = 0; i < 500; ++i) scale.sample(1.f / 60.f, 8.f);
    for (int i = 0; i < 500; ++i) scale.sample(.010f, 16.f);
    CHECK(scale.pixelFraction() == 1.f);
    for (int i = 0; i < 120; ++i) scale.sample(1.f / 60.f, 13.f);
    CHECK(scale.pixelFraction() < .99f);
}

TEST_CASE("draw distance responds to sustained frame times and recovers with headroom") {
    DrawDistance distance;
    for (int i = 0; i < 10; ++i) distance.sample(.023f);
    CHECK(distance.scale() == 1.0f);
    for (int i = 0; i < 100; ++i) distance.sample(.023f);
    CHECK(distance.scale() == doctest::Approx(.7f));
    for (int i = 0; i < 600; ++i) distance.sample(.025f);
    CHECK(distance.scale() == doctest::Approx(.3f));
    for (int i = 0; i < 100; ++i) distance.sample(.0185f);
    CHECK(distance.scale() == doctest::Approx(.3f));
    for (int i = 0; i < 1400; ++i) distance.sample(.015f);
    CHECK(distance.scale() == 1.0f);
}


#include <atomic>
#include <condition_variable>
#include <mutex>

namespace {

struct DelayedContent final : stream_test::Content {
    DelayedContent() : Content(2) {}
    CellMesh makeCell(grid::CellCoord cell, int lod) const override {
        if (cell == grid::CellCoord{0, 0} && lod == 0) {
            std::unique_lock lock(mutex);
            started = true;
            wake.wait_for(lock, std::chrono::seconds(10), [&] { return released; });
        }
        return Content::makeCell(cell, lod);
    }
    void release() {
        std::lock_guard lock(mutex);
        released = true;
        wake.notify_all();
    }
    mutable std::atomic<bool> started{false};
    mutable std::mutex mutex;
    mutable std::condition_variable wake;
    bool released = false;
};

struct ReleaseOnExit {
    DelayedContent& content;
    ~ReleaseOnExit() { content.release(); }
};

}

TEST_CASE("stream upload budget defers ready meshes and permits one oversized mesh") {
    World world(std::make_shared<stream_test::Content>(2), 2, false);
    for (int i = 0; i < 10; ++i) {
        const auto changes = world.update({128, 128}, 0);
        CHECK(changes.uploads.empty());
        CHECK(world.stats().uploaded == 0);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::size_t uploaded = 0;
    stream_test::until([&] {
        const auto changes = world.update({128, 128}, 1);
        CHECK(changes.uploads.size() <= 1);
        if (!changes.uploads.empty()) {
            CHECK(changes.uploads.front().bytes() > 1);
            CHECK(world.stats().uploaded == changes.uploads.front().bytes());
            ++uploaded;
        }
        return world.idle();
    });
    CHECK(uploaded == 16);
}

TEST_CASE("out-of-order completion cannot replace a newer LOD with a stale mesh") {
    const auto content = std::make_shared<DelayedContent>();
    World world(content, 2, false);
    ReleaseOnExit release{*content};
    stream_test::until([&] {
        world.update({128, 128}, 1 << 20);
        return content->started.load();
    });
    CHECK(world.residentLod({0, 0}) == world::kNone);

    stream_test::until([&] {
        world.update({4000, 128}, 1 << 20);
        return world.residentLod({0, 0}) == 2;
    });
    content->release();
    stream_test::until([&] {
        const auto changes = world.update({4000, 128}, 1 << 20);
        for (const auto& mesh : changes.uploads)
            if (mesh.cell == grid::CellCoord{0, 0}) CHECK(mesh.lod == 2);
        CHECK(world.residentLod({0, 0}) == 2);
        return world.idle();
    });
}

TEST_CASE("obsolete completed meshes cannot repopulate evicted cells") {
    const auto content = std::make_shared<DelayedContent>();
    World world(content, 2, false);
    ReleaseOnExit release{*content};
    stream_test::until([&] {
        world.update({128, 128}, 0);
        return content->started.load();
    });
    world.update({20000, 128}, 0);
    content->release();
    stream_test::until([&] {
        const auto changes = world.update({20000, 128}, 1 << 20);
        CHECK(changes.uploads.empty());
        CHECK(world.residentLod({0, 0}) == world::kNone);
        return world.idle();
    });
    CHECK((world.stats().resident == std::array<int, gen::kLodCount>{}));
}

TEST_CASE("adaptive GPU timing samples both busy and ordinary frames without counting missing queries as free") {
    GpuSamples samples;
    for (int i=0;i<16;++i) {
        REQUIRE(samples.record());
        CHECK(samples.budget(7.f)==7.f);
        CHECK(samples.budget(0.f)==0.f);
    }
    GpuSamples sparse;
    sparse.sparseDevice=true;
    for (int i=0;i<16;++i) REQUIRE(sparse.record());
    REQUIRE(sparse.budget(0.f)==0.f);
    int last=-1,observed=0;
    float expected=0.f;
    int phases[8]{};
    for (int i=0;i<19*8;++i) {
        const auto timed=sparse.record();
        if (timed) {
            if (last>=0) CHECK(i-last>=4);
            ++observed;
            ++phases[i%8];
            last=i;
            expected=8.f+(i%8);
        }
        CHECK(i-last<6);
        CHECK(sparse.budget(timed ? expected : 0.f)==expected);
    }
    CHECK(observed==32);
    for (int n:phases) CHECK(n==4);
}

TEST_CASE("flight preview tracks rapid motion and missing distant ground ahead") {
    CHECK_FALSE(world::rapidFlight({5,0,0},1./60.));
    CHECK(world::rapidFlight({0,30,0},1./60.));
    CHECK_FALSE(world::rapidFlight({100,0,0},0.));
    CHECK_FALSE(world::distantAhead({0,800},{0,1}));
    CHECK_FALSE(world::distantAhead({0,-8000},{0,1}));
    CHECK(world::distantAhead({1000,8000},{0,1}));
    World w(std::make_shared<stream_test::Content>(16),2,true);
    w.update({0,0},0);
    CHECK(w.loadingAhead({1,0}));
    stream_test::until([&] { w.update({0,0},16u<<20); return w.idle(); });
    CHECK_FALSE(w.loadingAhead({1,0}));
}

TEST_CASE("flight preview caches a small grid and preserves the sign of the shoreline") {
    const auto patch=world::FlightPreview::around({0,0},70000.);
    CHECK(patch==world::FlightPreview::around({-5000,5000},70000.));
    CHECK_FALSE(patch==world::FlightPreview::around({0,0},1100000.));
    const terrain::Island land(42);
    const auto mesh=patch.mesh(land,{});
    REQUIRE(mesh.vertices.size()==41*41);
    CHECK(mesh.groundIndices==40*40*6);
    CHECK(mesh.bytes()<100*1024);
    CHECK(mesh.vertices[mesh.vertices.size()/2].uv.y>0);
    CHECK(mesh.vertices.front().uv.y<0);
    int tilted=0;
    for (const auto& v:mesh.vertices) {
        const auto n=pack::unOctNormal(v.normalMaterial);
        CHECK(n.y>0.f);
        tilted+=std::abs(n.x)+std::abs(n.z)>.002f;
    }
    CHECK(tilted>0);
    for (auto index:mesh.indices) REQUIRE(index<mesh.vertices.size());
}

#include "stream_fixture.hpp"
#include "tree_detail.hpp"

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
    // The second worker finishes the replacement while the original is held.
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

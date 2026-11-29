#include "ski_render/frame_sync.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using ski::render::FrameRing;
using ski::render::RetireQueue;

TEST_CASE("FrameRing cycles through two slots", "[render][framesync]") {
    FrameRing ring{2};

    CHECK(ring.frames_in_flight() == 2);
    CHECK(ring.slot() == 0);
    CHECK(ring.frame_number() == 0);

    CHECK(ring.advance() == 1);
    CHECK(ring.slot() == 1);
    CHECK(ring.frame_number() == 1);

    CHECK(ring.advance() == 0);
    CHECK(ring.frame_number() == 2);

    CHECK(ring.advance() == 1);
    CHECK(ring.frame_number() == 3);
}

TEST_CASE("FrameRing treats zero frames in flight as one", "[render][framesync]") {
    FrameRing ring{0};
    CHECK(ring.frames_in_flight() == 1);
    CHECK(ring.slot() == 0);
    CHECK(ring.advance() == 0);
    CHECK(ring.frame_number() == 1);
}

TEST_CASE("FrameRing cycles through three slots", "[render][framesync]") {
    FrameRing ring{3};
    CHECK(ring.advance() == 1);
    CHECK(ring.advance() == 2);
    CHECK(ring.advance() == 0);
    CHECK(ring.advance() == 1);
}

TEST_CASE("RetireQueue flushes only the requested slot", "[render][framesync]") {
    RetireQueue queue{2};
    std::vector<std::string> destroyed;

    queue.retire(0, [&destroyed] { destroyed.push_back("slot0-a"); });
    queue.retire(0, [&destroyed] { destroyed.push_back("slot0-b"); });
    queue.retire(1, [&destroyed] { destroyed.push_back("slot1-a"); });

    CHECK(queue.pending() == 3);
    CHECK(queue.pending(0) == 2);
    CHECK(queue.pending(1) == 1);

    queue.flush(0);

    REQUIRE(destroyed.size() == 2);
    CHECK(destroyed[0] == "slot0-a");  // insertion order preserved
    CHECK(destroyed[1] == "slot0-b");
    CHECK(queue.pending() == 1);
    CHECK(queue.pending(0) == 0);
    CHECK(queue.pending(1) == 1);

    queue.flush(1);

    REQUIRE(destroyed.size() == 3);
    CHECK(destroyed[2] == "slot1-a");
    CHECK(queue.pending() == 0);
}

TEST_CASE("RetireQueue flush_all drains every slot", "[render][framesync]") {
    RetireQueue queue{3};
    int destroyed = 0;

    for (uint32_t slot = 0; slot < 3; ++slot) {
        queue.retire(slot, [&destroyed] { ++destroyed; });
    }

    CHECK(queue.pending() == 3);
    queue.flush_all();
    CHECK(destroyed == 3);
    CHECK(queue.pending() == 0);

    // Draining an empty queue is a no-op.
    queue.flush_all();
    CHECK(destroyed == 3);
}

TEST_CASE("RetireQueue ignores empty deleters and wraps slot indices", "[render][framesync]") {
    RetireQueue queue{2};
    int destroyed = 0;

    queue.retire(0, {});
    CHECK(queue.pending() == 0);

    queue.retire(2, [&destroyed] { ++destroyed; });  // 2 % 2 == 0
    CHECK(queue.pending(0) == 1);

    queue.flush(2);  // flushes bucket 0 as well
    CHECK(destroyed == 1);
    CHECK(queue.pending() == 0);
}

TEST_CASE("RetireQueue with zero slots still has one bucket", "[render][framesync]") {
    RetireQueue queue{0};
    int destroyed = 0;

    CHECK(queue.slots() == 1);
    queue.retire(5, [&destroyed] { ++destroyed; });
    CHECK(queue.pending() == 1);
    queue.flush_all();
    CHECK(destroyed == 1);
}

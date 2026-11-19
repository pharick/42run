// The input bookkeeping the three backends share (platform/input_tracker.hpp): levels, edges
// and sums between two polls. No window and no OS: the tracker is plain state.

#include "platform/input_tracker.hpp"
#include "platform/platform.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>

using platform::InputState;
using platform::InputTracker;
using platform::Key;
using platform::keyIndex;

namespace {

bool nothingPressed(const InputState& state) {
    return std::ranges::none_of(state.pressed, [](bool pressed) { return pressed; });
}

} // namespace

TEST_CASE("InputTracker starts with nothing held, pressed or moved", "[platform][input]") {
    const InputTracker tracker;
    const InputState& state = tracker.state();
    CHECK(std::ranges::none_of(state.down, [](bool down) { return down; }));
    CHECK(nothingPressed(state));
    CHECK(state.mouse.x == 0.0F);
    CHECK(state.mouse.y == 0.0F);
    CHECK(state.mouse.dx == 0.0F);
    CHECK(state.mouse.dy == 0.0F);
    CHECK(state.mouse.scroll == 0.0F);
    CHECK_FALSE(state.mouse.leftButtonDown);
    CHECK_FALSE(state.mouse.rightButtonDown);
}

TEST_CASE("InputTracker: a key is a level and, on its way down, an edge", "[platform][input]") {
    InputTracker tracker;
    tracker.beginPoll();
    tracker.key(Key::Space, /*down=*/true);

    SECTION("down sets the level and the press of that key alone") {
        CHECK(tracker.down(Key::Space));
        CHECK(tracker.state().down[keyIndex(Key::Space)]);
        CHECK(tracker.state().pressed[keyIndex(Key::Space)]);
        CHECK_FALSE(tracker.down(Key::Left));
        CHECK_FALSE(tracker.state().pressed[keyIndex(Key::Left)]);
    }
    SECTION("the next poll clears the press and keeps the level") {
        tracker.beginPoll();
        CHECK(tracker.down(Key::Space));
        CHECK(nothingPressed(tracker.state()));
    }
    SECTION("up clears the level; it is no press, and it does not take one back") {
        tracker.key(Key::Space, /*down=*/false);
        CHECK_FALSE(tracker.down(Key::Space));
        CHECK(tracker.state().pressed[keyIndex(Key::Space)]); // down and up inside one poll

        tracker.beginPoll();
        tracker.key(Key::Left, /*down=*/false);
        CHECK(nothingPressed(tracker.state()));
    }
    SECTION("every down counts: dropping the OS repeats is the backend's job") {
        tracker.beginPoll();
        tracker.key(Key::Space, /*down=*/true);
        CHECK(tracker.state().pressed[keyIndex(Key::Space)]);
    }
}

TEST_CASE("InputTracker: the mouse's motion and scroll are sums over one poll",
          "[platform][input]") {
    InputTracker tracker;
    tracker.beginPoll();
    tracker.mouseMove(10.0F, 20.0F);
    tracker.mouseMove(13.0F, 18.0F);
    tracker.scroll(1.0F);
    tracker.scroll(-0.25F);

    SECTION("the position is the last one, the motion the whole way there") {
        const platform::MouseState& mouse = tracker.state().mouse;
        CHECK(mouse.x == 13.0F);
        CHECK(mouse.y == 18.0F);
        CHECK(mouse.dx == 13.0F);
        CHECK(mouse.dy == 18.0F);
        CHECK(mouse.scroll == 0.75F);
    }
    SECTION("the next poll clears the motion and the scroll, not the position") {
        tracker.beginPoll();
        const platform::MouseState& mouse = tracker.state().mouse;
        CHECK(mouse.x == 13.0F);
        CHECK(mouse.y == 18.0F);
        CHECK(mouse.dx == 0.0F);
        CHECK(mouse.dy == 0.0F);
        CHECK(mouse.scroll == 0.0F);

        tracker.mouseMove(12.0F, 21.0F);
        CHECK(tracker.state().mouse.dx == -1.0F);
        CHECK(tracker.state().mouse.dy == 3.0F);
    }
}

TEST_CASE("InputTracker: each mouse button is its own level and outlives a poll",
          "[platform][input]") {
    InputTracker tracker;
    tracker.mouseButton(/*left=*/true, /*down=*/true);
    CHECK(tracker.state().mouse.leftButtonDown);
    CHECK_FALSE(tracker.state().mouse.rightButtonDown);

    tracker.mouseButton(/*left=*/false, /*down=*/true);
    tracker.beginPoll();
    CHECK(tracker.state().mouse.leftButtonDown);
    CHECK(tracker.state().mouse.rightButtonDown);

    tracker.mouseButton(/*left=*/true, /*down=*/false);
    CHECK_FALSE(tracker.state().mouse.leftButtonDown);
    CHECK(tracker.state().mouse.rightButtonDown);
}

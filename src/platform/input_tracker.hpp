#pragma once

#include "platform/platform.hpp"

namespace platform {

/**
 * The input bookkeeping every backend shares. It holds the InputState between two polls and
 * turns key and mouse events into its levels, edges and sums; a backend translates its OS
 * events into these calls and nothing more. Never allocates.
 */
class InputTracker {
public:
    /** Starts a poll: clears the presses, the motion and the scroll of the last one. */
    void beginPoll() noexcept {
        state_.pressed.fill(false);
        state_.mouse.dx = 0.0F;
        state_.mouse.dy = 0.0F;
        state_.mouse.scroll = 0.0F;
    }

    /**
     * A key went down or up. Every down counts as a press: the caller drops the repeats the OS
     * sends for a held key first.
     */
    void key(Key key, bool down) noexcept {
        const std::size_t i = keyIndex(key);
        state_.down[i] = down;
        if (down) {
            state_.pressed[i] = true;
        }
    }

    /** True while `key` is held. */
    [[nodiscard]] bool down(Key key) const noexcept { return state_.down[keyIndex(key)]; }

    /** The pointer is at (`x`, `y`), window points; the way there adds to this poll's motion. */
    void mouseMove(float x, float y) noexcept {
        state_.mouse.dx += x - state_.mouse.x;
        state_.mouse.dy += y - state_.mouse.y;
        state_.mouse.x = x;
        state_.mouse.y = y;
    }

    /** The left button, or with `left` false the right one, went down or up. */
    void mouseButton(bool left, bool down) noexcept {
        if (left) {
            state_.mouse.leftButtonDown = down;
        } else {
            state_.mouse.rightButtonDown = down;
        }
    }

    /** The wheel turned `notches` steps, positive away from the user. */
    void scroll(float notches) noexcept { state_.mouse.scroll += notches; }

    /** The input as of the events so far; what pollEvents hands out. */
    [[nodiscard]] const InputState& state() const noexcept { return state_; }

private:
    InputState state_{};
};

} // namespace platform

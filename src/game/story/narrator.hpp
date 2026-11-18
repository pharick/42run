#pragma once

#include "game/story/story.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace game {

/**
 * Picks what Mint says. Told what happens with raise(); current() is the line to show. A
 * run's line stays kHold seconds and is followed by kCooldown seconds of silence. A screen's
 * line lies over the run's and stays until dismiss(), the next Start or reset(); the run's
 * line and its clock go on under it untouched, so a pause changes nothing in a run's lines.
 */
class Narrator {
public:
    static constexpr float kHold{3.0F};     // seconds a run's line stays up
    static constexpr float kCooldown{4.0F}; // seconds of silence after it

    explicit Narrator(Story story);

    /** Starts over for a run with `seed`: nothing showing, no cooldown, every count at 0. */
    void reset(std::uint32_t seed) noexcept;
    /**
     * Tells what happened. Crash, Best, Pause, Menu, Start and Milestone always take the bubble;
     * Coins, Faster and Near are dropped while a line is up or the cooldown runs. Never
     * allocates.
     */
    void raise(StoryEvent event) noexcept;
    /** Advances the hold and the cooldown by `deltaTime` seconds of run time. */
    void update(float deltaTime) noexcept;
    /** Takes a screen's line down, when the screen goes. */
    void dismiss() noexcept;
    /** The line to show now, or null. Valid until the narrator moves or dies. */
    [[nodiscard]] const StoryLine* current() const noexcept;

private:
    /** One line of the story by where it is: its event, and its place among that event's. */
    struct Pick {
        StoryEvent event{StoryEvent::Start};
        std::size_t index{0};
    };

    /**
     * The line for this raise of `event`: a function of the seed, the event and how often it
     * was picked this run, so no other event can change it. Never the line this event had
     * the time before.
     */
    [[nodiscard]] Pick pick(StoryEvent event) noexcept;

    static constexpr std::size_t kNoLine{static_cast<std::size_t>(-1)}; // nothing picked yet

    Story story_;
    std::uint32_t seed_{0};
    std::array<std::uint32_t, kStoryEventCount> picked_{}; // picks of each event this run
    /** The line each event had last, or kNoLine. Per event, so a pause cannot move a run's. */
    std::array<std::size_t, kStoryEventCount> lastOf_{};
    std::optional<Pick> run_;    // the run's line; it shows while hold_ is above 0
    std::optional<Pick> screen_; // a screen's line; it lies over the run's until dismissed
    float hold_{0.0F};           // seconds the run's line still stays up
    float cooldown_{0.0F};       // seconds of silence still to go after it
};

} // namespace game

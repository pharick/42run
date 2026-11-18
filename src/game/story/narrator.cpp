#include "game/story/narrator.hpp"

#include <algorithm>
#include <span>
#include <utility>

namespace game {

namespace {

/** True for the events of a screen: their line stays up as long as the screen does. */
constexpr bool ofScreen(StoryEvent event) noexcept {
    return event == StoryEvent::Crash || event == StoryEvent::Best || event == StoryEvent::Pause ||
           event == StoryEvent::Menu;
}

/**
 * Three numbers stirred into one, every bit of each reaching every bit of the result (the
 * finishing steps of MurmurHash3). Written out, not taken from <random>: a distribution there
 * may give different numbers on another standard library, and a seed must replay everywhere.
 */
constexpr std::uint32_t mixed(std::uint32_t seed, std::uint32_t event,
                              std::uint32_t count) noexcept {
    std::uint32_t h = seed ^ (event * 0x9E3779B9U) ^ (count * 0x85EBCA6BU);
    h ^= h >> 16U;
    h *= 0x85EBCA6BU;
    h ^= h >> 13U;
    h *= 0xC2B2AE35U;
    h ^= h >> 16U;
    return h;
}

} // namespace

Narrator::Narrator(Story story) : story_{std::move(story)} {
    lastOf_.fill(kNoLine);
}

void Narrator::reset(std::uint32_t seed) noexcept {
    seed_ = seed;
    picked_.fill(0);
    lastOf_.fill(kNoLine);
    run_.reset();
    screen_.reset();
    hold_ = 0.0F;
    cooldown_ = 0.0F;
}

void Narrator::raise(StoryEvent event) noexcept {
    if (ofScreen(event)) {
        // Over the run's line, whose hold and cooldown stay as they are: a pause must not
        // change which of the run's later events get through.
        screen_ = pick(event);
        return;
    }

    // A run's event. The start of a run always speaks, and ends the menu's line. So does a
    // milestone: they are far apart, and a smaller event just before one must not silence it.
    // The others are dropped while a line is up or the silence after it lasts. A dropped
    // event is not counted, so it does not move the picks that follow.
    if (event == StoryEvent::Start) {
        screen_.reset();
    } else if (event != StoryEvent::Milestone && (hold_ > 0.0F || cooldown_ > 0.0F)) {
        return;
    }
    run_ = pick(event);
    hold_ = kHold;
    cooldown_ = 0.0F;
}

void Narrator::update(float deltaTime) noexcept {
    if (hold_ > 0.0F) {
        hold_ -= deltaTime;
        if (hold_ <= 0.0F) {
            // The step that ends the hold starts the silence, less what it overshot by.
            cooldown_ = std::max(0.0F, kCooldown + hold_);
            hold_ = 0.0F;
        }
    } else if (cooldown_ > 0.0F) {
        cooldown_ = std::max(0.0F, cooldown_ - deltaTime);
    }
}

void Narrator::dismiss() noexcept {
    screen_.reset();
}

const StoryLine* Narrator::current() const noexcept {
    if (screen_) {
        return &story_.lines(screen_->event)[screen_->index];
    }
    if (run_ && hold_ > 0.0F) {
        return &story_.lines(run_->event)[run_->index];
    }
    return nullptr;
}

Narrator::Pick Narrator::pick(StoryEvent event) noexcept {
    const auto slot = static_cast<std::size_t>(event);
    const std::size_t count = story_.lines(event).size(); // at least Story::kMinLines
    std::size_t index = mixed(seed_, static_cast<std::uint32_t>(slot), picked_[slot]) % count;
    if (index == lastOf_[slot]) {
        index = (index + 1) % count; // never the line this event had the time before
    }
    ++picked_[slot];
    lastOf_[slot] = index;
    return {.event = event, .index = index};
}

} // namespace game

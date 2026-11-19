#pragma once

#include "game/story/face.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace game {

/** What Mint can speak about: one kind of line in story.txt each. */
enum class StoryEvent : std::uint8_t {
    Start,
    Milestone,
    Coins,
    Faster,
    Near,
    Crash,
    Best,
    Pause,
    Menu,
};

inline constexpr int kStoryEventCount{9};

/** One thing Mint can say: when, with which face, and the words. */
struct StoryLine {
    StoryEvent event{StoryEvent::Start};
    Face face{Face::Focus};
    std::string text; // ASCII 32 to 126, at most Story::kMaxText characters
};

/** Every line of story.txt, grouped by event. A whole story or none. */
class Story {
public:
    static constexpr std::size_t kMaxText{28}; // characters, what fits the bubble
    static constexpr std::size_t kMinLines{2}; // per event

    /**
     * Parses the text of story.txt; `name` labels diagnostics. Prints "<name>:<line>: <reason>"
     * for a bad line and "<name>: <reason>" for an event with fewer than kMinLines, and returns
     * nullopt.
     */
    [[nodiscard]] static std::optional<Story> parse(std::string_view data, std::string_view name);
    /** Reads and parses `path`; prints the reason and returns nullopt on failure. */
    [[nodiscard]] static std::optional<Story> load(const std::filesystem::path& path);

    /** The lines of `event`, in file order. */
    [[nodiscard]] std::span<const StoryLine> lines(StoryEvent event) const noexcept;

private:
    Story() = default; // only parse() makes one: a story with a missing event cannot exist

    std::vector<StoryLine> lines_; // every line, one event after another, file order inside each
    /** Where each event's lines start in `lines_`; one more entry, the end of the last. */
    std::array<std::size_t, kStoryEventCount + 1> starts_{};
};

} // namespace game

#include "game/story/story.hpp"

#include "engine/io/io.hpp"
#include "engine/io/parsing.hpp"

#include <algorithm>
#include <iostream>
#include <system_error>
#include <utility>

namespace game {

namespace {

/** The events as story.txt spells them, in the order of StoryEvent. */
constexpr std::array<std::string_view, kStoryEventCount> kEventNames{
    "start", "milestone", "coins", "faster", "near", "crash", "best", "pause", "menu",
};

/** The faces as story.txt spells them, in the order of Face. */
constexpr std::array<std::string_view, kFaceCount> kFaceNames{
    "focus", "grin", "ouch", "panic", "smug", "teary", "wow", "yikes",
};

/** The position of `name` in `names`, or nullopt. */
template <std::size_t N>
std::optional<std::size_t> indexOf(const std::array<std::string_view, N>& names,
                                   std::string_view name) noexcept {
    const auto found = std::ranges::find(names, name);
    if (found == names.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(found - names.begin());
}

/** `text` without the blanks at its two ends; the ones inside stay. */
std::string_view trimmed(std::string_view text) noexcept {
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

/**
 * Reads "<event> <face> <text to the end of the line>" into `out`. Returns the reason on a
 * bad line, else an empty string; `isLine` is false for a blank line or a comment.
 */
std::string parseLine(std::string_view line, StoryLine& out, bool& isLine) {
    isLine = false;
    std::string_view token = engine::nextToken(line);
    if (token.empty() || token[0] == '#') {
        return {};
    }
    isLine = true;

    const std::optional<std::size_t> event = indexOf(kEventNames, token);
    if (!event) {
        return "unknown event '" + std::string(token) + "'";
    }
    out.event = static_cast<StoryEvent>(*event);

    token = engine::nextToken(line);
    if (token.empty()) {
        return "expected a face";
    }
    const std::optional<std::size_t> face = indexOf(kFaceNames, token);
    if (!face) {
        return "unknown face '" + std::string(token) + "'";
    }
    out.face = static_cast<Face>(*face);

    // The text is what is left of the line, with the spaces between its words.
    const std::string_view text = trimmed(line);
    if (text.empty()) {
        return "expected the text";
    }
    if (text.size() > Story::kMaxText) {
        return "text is " + std::to_string(text.size()) + " characters, at most " +
               std::to_string(Story::kMaxText) + " fit the bubble";
    }
    // What the interface font can draw. A tab counts as outside, so it cannot hide in a line.
    if (!std::ranges::all_of(text, [](char c) { return c >= ' ' && c <= '~'; })) {
        return "text has a character outside ASCII 32 to 126";
    }
    out.text = std::string(text);
    return {};
}

} // namespace

std::optional<Story> Story::parse(std::string_view data, std::string_view name) {
    // Built in a local story: a bad line returns nothing, so no half-read story can get out.
    Story story;
    int lineNumber{0};
    while (!data.empty()) {
        ++lineNumber;
        StoryLine line;
        bool isLine{false};
        const std::string reason = parseLine(engine::nextLine(data), line, isLine);
        if (!reason.empty()) {
            std::cerr << engine::parseError(name, lineNumber, reason) << "\n";
            return std::nullopt;
        }
        if (isLine) {
            story.lines_.push_back(std::move(line));
        }
    }

    // One event after another. Stable, so the lines of an event keep the file's order, which
    // is the order the narrator's pick counts in.
    std::ranges::stable_sort(story.lines_, {}, &StoryLine::event);

    std::size_t next{0};
    for (std::size_t event = 0; event < kEventNames.size(); ++event) {
        story.starts_[event] = next;
        while (next < story.lines_.size() &&
               static_cast<std::size_t>(story.lines_[next].event) == event) {
            ++next;
        }
        const std::size_t count = next - story.starts_[event];
        if (count < kMinLines) {
            std::cerr << engine::parseError(name, "event '" + std::string(kEventNames[event]) +
                                                      "' has " + std::to_string(count) +
                                                      (count == 1 ? " line" : " lines") +
                                                      ", needs " + std::to_string(kMinLines))
                      << "\n";
            return std::nullopt;
        }
    }
    story.starts_[kEventNames.size()] = next;

    return story;
}

std::optional<Story> Story::load(const std::filesystem::path& path) {
    std::error_code ec;
    const std::optional<std::string> data = engine::readTextFile(path, ec);
    if (!data) {
        std::cerr << engine::readFileError(path, ec) << "\n";
        return std::nullopt;
    }
    return parse(*data, path.string());
}

std::span<const StoryLine> Story::lines(StoryEvent event) const noexcept {
    const auto index = static_cast<std::size_t>(event);
    return {lines_.data() + starts_[index], starts_[index + 1] - starts_[index]};
}

} // namespace game

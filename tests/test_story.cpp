// M4.18c: game::Story, the parser of assets/story.txt. One line per entry, "<event> <face>
// <text to the end of the line>"; a whole story or none. Small inline files for each rule of
// the grammar and each diagnostic, then the shipped file: every event has its lines, and every
// line fits the speech bubble with the real font.

#include "engine/render/font.hpp"
#include "game/story/face.hpp"
#include "game/story/story.hpp"
#include "game/view/screens.hpp"
#include "platform/fs/fs.hpp"
#include "support/assets.hpp"
#include "support/capture_stderr.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

using game::Face;
using game::Story;
using game::StoryEvent;
using game::StoryLine;

namespace {

constexpr std::array<StoryEvent, game::kStoryEventCount> kEvents{
    StoryEvent::Start,  StoryEvent::Milestone, StoryEvent::Coins,
    StoryEvent::Faster, StoryEvent::Near,      StoryEvent::Crash,
    StoryEvent::Best,   StoryEvent::Pause,     StoryEvent::Menu,
};

// Two lines for every event: the least a story may hold.
constexpr std::string_view kSmallest = "start focus Go!\n"
                                       "start grin Go again!\n"
                                       "milestone smug One.\n"
                                       "milestone wow Two.\n"
                                       "coins grin Shiny!\n"
                                       "coins wow More!\n"
                                       "faster yikes Faster.\n"
                                       "faster panic Too fast.\n"
                                       "near yikes Close.\n"
                                       "near smug Planned.\n"
                                       "crash ouch Ouch.\n"
                                       "crash teary KO.\n"
                                       "best wow Record!\n"
                                       "best grin Best!\n"
                                       "pause focus Ready.\n"
                                       "pause smug Break.\n"
                                       "menu grin Hi.\n"
                                       "menu focus Run?\n";

// The story of `text`, which must parse. Aborts when it does not: Story has no public default
// constructor, so there is no value_or, and an abort keeps the access checked for clang-tidy.
Story parsed(std::string_view text) {
    std::optional<Story> story = Story::parse(text, "story.txt");
    if (!story) {
        std::abort();
    }
    return std::move(*story);
}

// What parsing `text` printed, after checking that it gave no story.
std::string refusal(std::string_view text) {
    const CaptureStderr err;
    CHECK_FALSE(Story::parse(text, "story.txt").has_value());
    return err.str();
}

// The smallest story with `line` as its first line: a bad one is then line 1.
std::string withFirst(std::string_view line) {
    return std::string(line) + "\n" + std::string(kSmallest);
}

} // namespace

TEST_CASE("Story::parse reads one entry per line: event, face, then the text", "[game][story]") {
    STATIC_CHECK(game::kStoryEventCount == 9);
    STATIC_CHECK(static_cast<int>(StoryEvent::Start) == 0);
    STATIC_CHECK(static_cast<int>(StoryEvent::Menu) == game::kStoryEventCount - 1);

    SECTION("the smallest story: two lines for each of the nine events") {
        const CaptureStderr err;
        const Story story = parsed(kSmallest);
        for (const StoryEvent event : kEvents) {
            INFO(static_cast<int>(event));
            const std::span<const StoryLine> lines = story.lines(event);
            REQUIRE(lines.size() == 2);
            CHECK(lines[0].event == event);
            CHECK(lines[1].event == event);
        }
        CHECK(err.str().empty()); // a good file prints nothing
    }
    SECTION("an entry keeps its face and its words") {
        const Story story = parsed(kSmallest);
        const std::span<const StoryLine> crash = story.lines(StoryEvent::Crash);
        CHECK(crash[0].face == Face::Ouch);
        CHECK(crash[0].text == "Ouch.");
        CHECK(crash[1].face == Face::Teary);
        CHECK(crash[1].text == "KO.");
        CHECK(story.lines(StoryEvent::Menu)[1].face == Face::Focus);
    }
    SECTION("the text runs to the end of the line and keeps the spaces between its words") {
        const Story story = parsed(withFirst("pause grin   Ready   when you are.  \t"));
        const std::span<const StoryLine> pause = story.lines(StoryEvent::Pause);
        REQUIRE(pause.size() == 3);
        // Trimmed at both ends, untouched inside. And first in the file is first of its event.
        CHECK(pause[0].text == "Ready   when you are.");
    }
    SECTION("every face name is known, in the order of the atlas") {
        constexpr std::array<std::string_view, game::kFaceCount> names{
            "focus", "grin", "ouch", "panic", "smug", "teary", "wow", "yikes"};
        std::string text;
        for (const std::string_view name : names) {
            text += "near " + std::string(name) + " x\n";
        }
        const Story story = parsed(text + std::string(kSmallest));
        const std::span<const StoryLine> lines = story.lines(StoryEvent::Near);
        REQUIRE(lines.size() == names.size() + 2);
        for (std::size_t i = 0; i < names.size(); ++i) {
            CHECK(lines[i].face == static_cast<Face>(i));
        }
    }
    SECTION("the lines of an event keep the file's order, wherever they stand in it") {
        // The narrator counts its picks in this order, so a reshuffle would change a replay.
        const Story story =
            parsed("crash ouch first\n" + std::string(kSmallest) + "crash ouch last\n");
        const std::span<const StoryLine> crash = story.lines(StoryEvent::Crash);
        REQUIRE(crash.size() == 4);
        CHECK(crash[0].text == "first");
        CHECK(crash[1].text == "Ouch.");
        CHECK(crash[2].text == "KO.");
        CHECK(crash[3].text == "last");
    }
    SECTION("comments and blank lines are skipped; Windows line ends are fine") {
        std::string text = "# what Mint says\r\n\r\n   \t\r\n  # indented comment\r\n";
        for (std::size_t at = 0; at < kSmallest.size();) {
            const std::size_t end = kSmallest.find('\n', at);
            text += std::string(kSmallest.substr(at, end - at)) + "\r\n";
            at = end + 1;
        }
        const Story story = parsed(text);
        CHECK(story.lines(StoryEvent::Start)[0].text == "Go!"); // no \r left on it
        CHECK(story.lines(StoryEvent::Menu).size() == 2);
    }
    SECTION("a file that does not end in a newline loses nothing") {
        std::string text(kSmallest);
        text.pop_back();
        CHECK(parsed(text).lines(StoryEvent::Menu)[1].text == "Run?");
    }
    SECTION("a text of exactly kMaxText characters fits") {
        const std::string longest(Story::kMaxText, 'x');
        const Story story = parsed(withFirst("coins grin " + longest));
        CHECK(story.lines(StoryEvent::Coins)[0].text == longest);
    }
}

TEST_CASE("Story::parse refuses a bad line and names it", "[game][story]") {
    SECTION("an unknown event") {
        CHECK(refusal(withFirst("jump grin Whee!")) == "story.txt:1: unknown event 'jump'\n");
    }
    SECTION("event names are lower case, as the file's head lists them") {
        CHECK(refusal(withFirst("Start grin Go!")) == "story.txt:1: unknown event 'Start'\n");
    }
    SECTION("no face") {
        CHECK(refusal(withFirst("crash")) == "story.txt:1: expected a face\n");
    }
    SECTION("an unknown face") {
        CHECK(refusal(withFirst("crash angry Hmph.")) == "story.txt:1: unknown face 'angry'\n");
    }
    SECTION("no text") {
        CHECK(refusal(withFirst("crash ouch")) == "story.txt:1: expected the text\n");
        CHECK(refusal(withFirst("crash ouch   \t ")) == "story.txt:1: expected the text\n");
    }
    SECTION("a text longer than the bubble") {
        const std::string tooLong(Story::kMaxText + 1, 'x');
        CHECK(refusal(withFirst("crash ouch " + tooLong)) ==
              "story.txt:1: text is 29 characters, at most 28 fit the bubble\n");
    }
    SECTION("a character the font cannot draw") {
        // UTF-8 for e with an acute accent: two bytes, both outside ASCII.
        CHECK(refusal(withFirst("crash ouch Caf\xC3\xA9?")) ==
              "story.txt:1: text has a character outside ASCII 32 to 126\n");
        // A tab between two words is not a space.
        CHECK(refusal(withFirst("crash ouch Oh\tno.")) ==
              "story.txt:1: text has a character outside ASCII 32 to 126\n");
    }
    SECTION("the line number counts blank lines and comments") {
        const std::string text = "# head\n\n" + std::string(kSmallest) + "\nbest sad Oh.\n";
        // 2 lines of head, 18 of story, 1 blank: the bad one is the 22nd.
        CHECK(refusal(text) == "story.txt:22: unknown face 'sad'\n");
    }
    SECTION("the first bad line stops the read: one diagnostic, not one per line") {
        const std::string text = "nope a b\nnope c d\n" + std::string(kSmallest);
        CHECK(refusal(text) == "story.txt:1: unknown event 'nope'\n");
    }
}

TEST_CASE("Story::parse needs two lines for every event: a whole story or none", "[game][story]") {
    STATIC_CHECK(Story::kMinLines == 2);

    SECTION("an event with one line") {
        // Drop the second `near` line of the smallest story.
        std::string text(kSmallest);
        const std::string dropped = "near smug Planned.\n";
        const std::size_t at = text.find(dropped);
        REQUIRE(at != std::string::npos);
        text.erase(at, dropped.size());
        CHECK(refusal(text) == "story.txt: event 'near' has 1 line, needs 2\n");
    }
    SECTION("an event with none: the first one missing is named") {
        std::string text;
        for (std::size_t at = 0; at < kSmallest.size();) {
            const std::size_t end = kSmallest.find('\n', at);
            const std::string_view line = kSmallest.substr(at, end - at);
            if (!line.starts_with("coins") && !line.starts_with("menu")) {
                text += std::string(line) + "\n";
            }
            at = end + 1;
        }
        CHECK(refusal(text) == "story.txt: event 'coins' has 0 lines, needs 2\n");
    }
    SECTION("an empty file, or one of comments only") {
        CHECK(refusal("") == "story.txt: event 'start' has 0 lines, needs 2\n");
        CHECK(refusal("# nothing yet\n\n") == "story.txt: event 'start' has 0 lines, needs 2\n");
    }
}

TEST_CASE("Story::load reads assets/story.txt: every event speaks and every line fits",
          "[game][story][assets]") {
    const std::filesystem::path path =
        std::filesystem::path(platform::fs::assetRoot()) / "story.txt";

    SECTION("a missing file prints why and gives no story") {
        const CaptureStderr err;
        CHECK_FALSE(Story::load(path.parent_path() / "no_story.txt").has_value());
        CHECK(err.str().find("no_story.txt: cannot read file") != std::string::npos);
    }
    SECTION("the shipped story") {
        std::optional<Story> loaded = Story::load(path);
        REQUIRE(loaded.has_value());
        if (!loaded) {
            std::abort(); // never reached; it keeps the access below checked for clang-tidy
        }
        const Story story = std::move(*loaded);
        const engine::Font font = assets::shippedFont();
        namespace screens = game::screens;
        // Where the bubble's text starts on a screen, and how much of the solid panel is left.
        const float left =
            screens::kFaceLeft + screens::kFaceSize + screens::kBubbleGap + screens::kBubblePadLeft;
        const float room = screens::kPanelSolid - left - screens::kBubblePadRight;

        std::size_t total = 0;
        for (const StoryEvent event : kEvents) {
            const std::span<const StoryLine> lines = story.lines(event);
            INFO("event " << static_cast<int>(event));
            CHECK(lines.size() >= Story::kMinLines);
            for (std::size_t i = 0; i < lines.size(); ++i) {
                INFO(lines[i].text);
                CHECK(lines[i].event == event);
                CHECK(static_cast<int>(lines[i].face) < game::kFaceCount);
                CHECK(font.width(lines[i].text, screens::kLineCap) < room);
                for (std::size_t j = 0; j < i; ++j) {
                    CHECK(lines[j].text != lines[i].text); // no line twice under one event
                }
            }
            total += lines.size();
        }
        CHECK(total >= 36); // four an event on average: enough that a run does not repeat
        // The two lines of the M4.18b mockups are still there.
        const auto says = [&](StoryEvent event, std::string_view text) {
            const std::span<const StoryLine> lines = story.lines(event);
            return std::ranges::any_of(lines,
                                       [&](const StoryLine& line) { return line.text == text; });
        };
        CHECK(says(StoryEvent::Pause, "Ready when you are."));
        CHECK(says(StoryEvent::Crash, "I can beat that."));
    }
}

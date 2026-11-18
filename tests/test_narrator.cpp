// M4.18c: game::Narrator, which picks what Mint says. A run's line stays kHold seconds and is
// followed by kCooldown seconds of silence; a screen's line lies over it until it is dismissed.
// The pick is a function of the seed, the event and how often that event was picked, so a seed
// replays its lines and a pause changes none of them. Driven with a small inline story: no
// assets, no GL.

#include "game/story/narrator.hpp"
#include "game/story/story.hpp"
#include "support/alloc_counter.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using game::Narrator;
using game::Story;
using game::StoryEvent;
using game::StoryLine;

namespace {

constexpr float kStep = 1.0F / 120.0F; // seconds, the game's fixed step

// Four lines for the events a run repeats, two for the rest. Each text names its event and
// its place, so a test can read which line came up.
constexpr std::string_view kStory = "start focus start 0\n"
                                    "start grin start 1\n"
                                    "start smug start 2\n"
                                    "start wow start 3\n"
                                    "milestone grin milestone 0\n"
                                    "milestone smug milestone 1\n"
                                    "milestone wow milestone 2\n"
                                    "milestone focus milestone 3\n"
                                    "coins grin coins 0\n"
                                    "coins wow coins 1\n"
                                    "faster yikes faster 0\n"
                                    "faster panic faster 1\n"
                                    "near yikes near 0\n"
                                    "near smug near 1\n"
                                    "crash ouch crash 0\n"
                                    "crash teary crash 1\n"
                                    "crash ouch crash 2\n"
                                    "best wow best 0\n"
                                    "best grin best 1\n"
                                    "pause focus pause 0\n"
                                    "pause smug pause 1\n"
                                    "pause grin pause 2\n"
                                    "menu grin menu 0\n"
                                    "menu focus menu 1\n";

// A narrator over kStory, reset for a run with `seed`. Aborts when the story does not parse:
// Story has no public default constructor, and an abort keeps the access checked for clang-tidy.
Narrator narrator(std::uint32_t seed) {
    std::optional<Story> story = Story::parse(kStory, "story.txt");
    if (!story) {
        std::abort();
    }
    Narrator made(std::move(*story));
    made.reset(seed);
    return made;
}

// What is up now, or "" for silence.
std::string said(const Narrator& n) {
    const StoryLine* line = n.current();
    return line == nullptr ? std::string() : line->text;
}

// `seconds` of run time, a fixed step at a time.
void wait(Narrator& n, float seconds) {
    const long steps = std::lround(seconds / kStep);
    for (long i = 0; i < steps; ++i) {
        n.update(kStep);
    }
}

// Past a run's line and the silence after it: the next event gets through.
void waitOut(Narrator& n) {
    wait(n, Narrator::kHold + Narrator::kCooldown + 0.1F);
}

} // namespace

TEST_CASE("Narrator: silent until told; a run's line stays kHold seconds", "[game][story]") {
    STATIC_CHECK(Narrator::kHold > 1.0F); // long enough to read
    STATIC_CHECK(Narrator::kCooldown > 0.0F);
    Narrator n = narrator(7);

    SECTION("nothing shows before the first event, however long it waits") {
        CHECK(n.current() == nullptr);
        wait(n, 10.0F);
        CHECK(n.current() == nullptr);
    }
    SECTION("the start of a run speaks at once, with one of the start lines") {
        n.raise(StoryEvent::Start);
        const StoryLine* line = n.current();
        REQUIRE(line != nullptr);
        CHECK(line->event == StoryEvent::Start);
        CHECK(line->text.starts_with("start "));
    }
    SECTION("the line is up for kHold seconds of run time, then it goes") {
        n.raise(StoryEvent::Start);
        const std::string line = said(n);
        wait(n, Narrator::kHold - 0.1F);
        CHECK(said(n) == line);
        wait(n, 0.2F);
        CHECK(n.current() == nullptr);
    }
    SECTION("time that is not given to update() does not pass: a paused run keeps its line") {
        n.raise(StoryEvent::Coins);
        const std::string line = said(n);
        n.update(0.0F);
        CHECK(said(n) == line);
    }
}

TEST_CASE("Narrator: a small event is dropped while a line is up or the silence lasts",
          "[game][story]") {
    // The small events of a run: a row of coins, the speed stepping up, a near miss.
    Narrator n = narrator(7);
    n.raise(StoryEvent::Start);
    const std::string start = said(n);

    SECTION("during the hold the line stays what it was") {
        wait(n, 1.0F);
        n.raise(StoryEvent::Faster);
        n.raise(StoryEvent::Coins);
        n.raise(StoryEvent::Near);
        CHECK(said(n) == start);
    }
    SECTION("during the silence after it nothing comes up") {
        wait(n, Narrator::kHold + 0.5F);
        REQUIRE(n.current() == nullptr);
        n.raise(StoryEvent::Coins);
        CHECK(n.current() == nullptr);
        // And the dropped event does not come back later: it is not queued.
        wait(n, Narrator::kCooldown + 1.0F);
        CHECK(n.current() == nullptr);
    }
    SECTION("once the silence is over the next event speaks") {
        wait(n, Narrator::kHold + Narrator::kCooldown - 0.1F);
        n.raise(StoryEvent::Faster);
        CHECK(n.current() == nullptr); // a tenth of a second too early
        wait(n, 0.2F);
        n.raise(StoryEvent::Faster);
        CHECK(said(n).starts_with("faster "));
    }
    SECTION("a milestone always speaks, over a smaller event's line or through its silence") {
        // With the shipped tuning the speed steps up at 200 m and the first milestone is at
        // 250 m, five seconds later: inside the seven of that line and its silence.
        waitOut(n);
        n.raise(StoryEvent::Faster);
        REQUIRE(said(n).starts_with("faster "));
        wait(n, 1.0F);
        n.raise(StoryEvent::Milestone);
        CHECK(said(n).starts_with("milestone "));
        // And through the silence, with its own hold starting over.
        wait(n, Narrator::kHold + 1.0F);
        REQUIRE(n.current() == nullptr);
        n.raise(StoryEvent::Milestone);
        CHECK(said(n).starts_with("milestone "));
        wait(n, Narrator::kHold - 0.1F);
        CHECK(n.current() != nullptr);
    }
    SECTION("the start of a run always speaks, over a line or through the silence") {
        // A retry right after a line: the new run opens with its own.
        wait(n, 1.0F);
        n.raise(StoryEvent::Start);
        CHECK(said(n).starts_with("start "));
        CHECK(said(n) != start); // and never the line just said
        // Its hold starts over.
        wait(n, Narrator::kHold - 0.1F);
        CHECK(n.current() != nullptr);
    }
}

TEST_CASE("Narrator: a screen's line lies over the run's until it is dismissed", "[game][story]") {
    Narrator n = narrator(7);

    SECTION("it shows at once, even over a run's line or in its silence") {
        n.raise(StoryEvent::Start);
        n.raise(StoryEvent::Pause);
        CHECK(said(n).starts_with("pause "));
        n.dismiss();
        wait(n, Narrator::kHold + 0.5F); // into the silence
        n.raise(StoryEvent::Crash);
        CHECK(said(n).starts_with("crash "));
    }
    SECTION("it stays however long: no hold applies to a screen") {
        n.raise(StoryEvent::Menu);
        const std::string menu = said(n);
        wait(n, 60.0F);
        CHECK(said(n) == menu);
    }
    SECTION("dismiss takes it down and brings the run's line back for the rest of its hold") {
        n.raise(StoryEvent::Start);
        const std::string start = said(n);
        wait(n, 1.0F);
        n.raise(StoryEvent::Pause);
        n.dismiss();
        CHECK(said(n) == start);
        wait(n, Narrator::kHold - 1.0F - 0.1F);
        CHECK(said(n) == start);
        wait(n, 0.2F);
        CHECK(n.current() == nullptr);
    }
    SECTION("dismiss with nothing under it leaves silence, and is harmless when nothing is up") {
        n.dismiss();
        CHECK(n.current() == nullptr);
        n.raise(StoryEvent::Pause);
        n.dismiss();
        CHECK(n.current() == nullptr);
    }
    SECTION("the start of a run ends the menu's line") {
        n.raise(StoryEvent::Menu);
        n.raise(StoryEvent::Start);
        CHECK(said(n).starts_with("start "));
    }
    SECTION("a record and a crash are two events with their own lines") {
        n.raise(StoryEvent::Best);
        CHECK(said(n).starts_with("best "));
        n.raise(StoryEvent::Crash);
        CHECK(said(n).starts_with("crash "));
    }
    SECTION("reset clears a screen's line too: the next run starts silent") {
        n.raise(StoryEvent::Crash);
        n.reset(8);
        CHECK(n.current() == nullptr);
    }
}

TEST_CASE("Narrator: never one line twice in a row, and every line gets its turn",
          "[game][story]") {
    for (const std::uint32_t seed : {0U, 1U, 7U, 42U, 4'000'000'000U}) {
        Narrator n = narrator(seed);
        INFO("seed " << seed);

        SECTION("an event with four lines, raised forty times") {
            std::set<std::string> used;
            std::string last;
            for (int i = 0; i < 40; ++i) {
                n.raise(StoryEvent::Milestone);
                REQUIRE(n.current() != nullptr);
                CHECK(said(n) != last);
                last = said(n);
                used.insert(last);
                waitOut(n);
            }
            CHECK(used.size() == 4);
        }
        SECTION("an event with two lines takes them in turn") {
            std::string last;
            for (int i = 0; i < 10; ++i) {
                n.raise(StoryEvent::Menu);
                CHECK(said(n) != last);
                last = said(n);
            }
        }
        SECTION("the same holds for a screen raised again and again: the pause") {
            std::string last;
            for (int i = 0; i < 12; ++i) {
                n.raise(StoryEvent::Pause);
                CHECK(said(n) != last);
                last = said(n);
                n.dismiss();
            }
        }
    }
}

TEST_CASE("Narrator: a seed replays its lines, and a pause changes none of them", "[game][story]") {
    // A run as the game would tell it: the start, then a mix of events a few seconds apart.
    // `pauseAt` puts a pause and a resume before that event of the script; -1 for none.
    const auto run = [](std::uint32_t seed, int pauseAt) {
        constexpr std::array<StoryEvent, 12> script{
            StoryEvent::Start,  StoryEvent::Milestone, StoryEvent::Coins,     StoryEvent::Milestone,
            StoryEvent::Faster, StoryEvent::Near,      StoryEvent::Milestone, StoryEvent::Coins,
            StoryEvent::Faster, StoryEvent::Milestone, StoryEvent::Near,      StoryEvent::Milestone,
        };
        Narrator n = narrator(seed);
        std::vector<std::string> lines;
        for (std::size_t i = 0; i < script.size(); ++i) {
            if (std::cmp_equal(i, pauseAt)) {
                n.raise(StoryEvent::Pause);
                n.dismiss();
            }
            // What this event put up: its own line, or "-" when it was dropped and the
            // bubble stayed as it was.
            const std::string before = said(n);
            n.raise(script[i]);
            lines.push_back(said(n) == before ? std::string("-") : said(n));
            // Uneven gaps: some events land in a hold or a silence and are dropped.
            wait(n, i % 3 == 0 ? 2.0F : 8.0F);
        }
        n.raise(StoryEvent::Crash);
        lines.push_back(said(n));
        return lines;
    };

    SECTION("the same seed says the same thing, event for event") {
        CHECK(run(7, -1) == run(7, -1));
        CHECK(run(123456, -1) == run(123456, -1));
    }
    SECTION("some events were dropped and some spoke: the script exercises both") {
        const std::vector<std::string> lines = run(7, -1);
        CHECK(std::ranges::count(lines, std::string("-")) > 0);
        CHECK(std::ranges::count_if(lines, [](const std::string& s) { return s != "-"; }) > 6);
    }
    SECTION("another seed says something else somewhere") {
        std::set<std::vector<std::string>> runs;
        for (std::uint32_t seed = 1; seed <= 8; ++seed) {
            runs.insert(run(seed, -1));
        }
        CHECK(runs.size() > 4); // eight seeds, most of them a different run
    }
    SECTION("a pause anywhere leaves every line of the run as it was") {
        const std::vector<std::string> plain = run(7, -1);
        for (int at = 0; at < 12; ++at) {
            INFO("paused before event " << at);
            CHECK(run(7, at) == plain);
        }
    }
    SECTION("an event's line depends on that event alone: other events between change nothing") {
        // Ten milestones in a row, and the same ten with a pause, a near miss and a row of
        // coins raised between each two. The milestones' lines must be the same ten.
        const auto milestones = [](bool busy) {
            Narrator n = narrator(7);
            std::vector<std::string> lines;
            for (int i = 0; i < 10; ++i) {
                n.raise(StoryEvent::Milestone);
                lines.push_back(said(n));
                waitOut(n);
                if (busy) {
                    n.raise(StoryEvent::Pause);
                    n.dismiss();
                    n.raise(StoryEvent::Near);
                    waitOut(n);
                    n.raise(StoryEvent::Coins);
                    waitOut(n);
                }
            }
            return lines;
        };
        CHECK(milestones(true) == milestones(false));
    }
    SECTION("reset with the seed replays from the top, in the same narrator") {
        Narrator n = narrator(31);
        std::vector<std::string> first;
        std::vector<std::string> second;
        for (std::vector<std::string>* lines : {&first, &second}) {
            n.reset(31);
            for (int i = 0; i < 6; ++i) {
                n.raise(StoryEvent::Milestone);
                lines->push_back(said(n));
                waitOut(n);
            }
        }
        CHECK(first == second);
    }
}

TEST_CASE("Narrator: a run allocates nothing, and current() points into the story",
          "[game][story]") {
    Narrator n = narrator(7);

    SECTION("raise, update, dismiss and current in a loop: no allocation") {
        const std::size_t before = g_allocations;
        for (int i = 0; i < 2000; ++i) {
            n.raise(i % 7 == 0 ? StoryEvent::Milestone : StoryEvent::Coins);
            if (i % 50 == 0) {
                n.raise(StoryEvent::Pause);
                n.dismiss();
            }
            n.update(kStep * 20.0F);
            (void)n.current();
        }
        n.reset(8);
        CHECK(g_allocations == before);
    }
    SECTION("the pointer is the same line while it is up, and survives a move of the narrator") {
        n.raise(StoryEvent::Start);
        const StoryLine* line = n.current();
        REQUIRE(line != nullptr);
        n.update(kStep);
        CHECK(n.current() == line);
        const std::string text = line->text;
        const Narrator moved = std::move(n);
        REQUIRE(moved.current() != nullptr);
        CHECK(moved.current()->text == text);
    }
}

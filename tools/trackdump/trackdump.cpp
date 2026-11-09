// trackdump: replays the spawner of a run without the game and prints the lane grid as text,
// one row per metre, so a tuning can be read off a file instead of felt at 16 m/s. Uses the
// real Kit, ChunkLibrary, Generator, Track and ObstacleField; needs no GL.
//
//   trackdump [--assets DIR] [--tuning FILE] [--seed N] [--meters N] [--out FILE]

#include "game/chunk.hpp"
#include "game/difficulty.hpp"
#include "game/generator.hpp"
#include "game/kit.hpp"
#include "game/lane_occupancy.hpp"
#include "game/lanes.hpp"
#include "game/obstacles.hpp"
#include "game/pattern.hpp"
#include "game/track.hpp"
#include "game/tuning.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <numeric>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

constexpr std::string_view kUsage =
    "usage: trackdump [--assets DIR] [--tuning FILE] [--seed N] [--meters N] [--out FILE]\n"
    "  --assets DIR   asset root (default: assets)\n"
    "  --tuning FILE  tuning file (default: DIR/tuning.txt)\n"
    "  --seed N       run seed (default: 42, the game's default)\n"
    "  --meters N     metres to simulate (default: 600, the shipped ramp)\n"
    "  --out FILE     write here instead of stdout\n";

constexpr float kDt = 1.0F / 120.0F; // seconds per simulated frame
constexpr float kMaxStep = 0.3F;     // m per sub-step, as Game::kMaxStep

/** The parsed command line; `error` set means the rest is meaningless. */
struct Options {
    std::filesystem::path assets{"assets"};
    std::optional<std::filesystem::path> tuning;
    std::optional<std::filesystem::path> out;
    std::uint32_t seed{42};
    int meters{600};
    std::string error;
};

template <typename T>
bool parseInteger(std::string_view text, T& out) {
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), out);
    return ec == std::errc{} && ptr == text.data() + text.size();
}

Options parseArgs(std::span<const char* const> args) {
    Options options;
    // Every flag takes a value, so a good iteration consumes two words.
    for (std::size_t i = 0; i < args.size(); i += 2) {
        const std::string_view arg = args[i];
        const bool hasValue = i + 1 < args.size();
        const std::string_view value = hasValue ? std::string_view(args[i + 1]) : "";
        if (arg == "--assets" && hasValue) {
            options.assets = value;
        } else if (arg == "--tuning" && hasValue) {
            options.tuning = std::filesystem::path(value);
        } else if (arg == "--out" && hasValue) {
            options.out = std::filesystem::path(value);
        } else if (arg == "--seed" && hasValue) {
            if (!parseInteger(value, options.seed)) {
                options.error = "trackdump: invalid --seed argument '" + std::string(value) + "'";
                return options;
            }
        } else if (arg == "--meters" && hasValue) {
            if (!parseInteger(value, options.meters) || options.meters <= 0) {
                options.error = "trackdump: invalid --meters argument '" + std::string(value) + "'";
                return options;
            }
        } else if (arg == "--assets" || arg == "--tuning" || arg == "--out" || arg == "--seed" ||
                   arg == "--meters") {
            options.error = "trackdump: missing argument for " + std::string(arg);
            return options;
        } else {
            options.error = "trackdump: unrecognized argument '" + std::string(arg) + "'";
            return options;
        }
    }
    return options;
}

/** One metre of track: a glyph per lane, filled as obstacles and ramps are seen. */
struct Row {
    std::array<char, game::kLaneCount> lanes{'.', '.', '.'};
};

/** A slot as the generator placed it, keyed by its entry metre for the chunk header lines. */
struct SlotNote {
    std::string name;
    float lightLevel{1.0F};
    float exitY{0.0F};
    float speed{0.0F}; // m/s when the slot was placed
};

/** Everything the replay collects, keyed by metre from the start line (0 = the start). */
struct Dump {
    std::map<int, Row> rows;
    std::map<int, SlotNote> slots;
    std::map<std::string, int> piecesByAsset;
    int pieces{0};
};

/** Metre index of world `z`: cell m covers (-(m + 1), -m], so a centre at -(m + 0.5) maps to m. */
int metreOf(float z) {
    return static_cast<int>(std::floor(-z));
}

void noteSlots(Dump& dump, std::span<const game::PlacedChunk> chunks, float speed) {
    for (const game::PlacedChunk& slot : chunks) {
        if (slot.prefab == nullptr) {
            continue;
        }
        const int entry = metreOf(slot.zEnd());
        if (dump.slots.contains(entry)) {
            continue;
        }
        dump.slots[entry] = SlotNote{.name = slot.prefab->name,
                                     .lightLevel = slot.lightLevel,
                                     .exitY = slot.prefab->exitY,
                                     .speed = speed};
        if (slot.prefab->exitY == 0.0F) {
            continue;
        }
        // The ramp and its margin, the cells fillSlot keeps clear (ObstacleField::markRamp).
        const float first =
            std::floor(-slot.prefab->rampZ) - static_cast<float>(game::ObstacleField::kRampMargin);
        const float last = std::ceil(-slot.prefab->rampZ + slot.prefab->rampLength) +
                           static_cast<float>(game::ObstacleField::kRampMargin);
        const auto from = static_cast<std::size_t>(std::max(first, 0.0F));
        const auto to = static_cast<std::size_t>(
            std::min(last, static_cast<float>(game::LaneOccupancy::kMeters)));
        for (std::size_t m = from; m < to; ++m) {
            Row& row = dump.rows[entry + static_cast<int>(m)];
            row.lanes.fill('^');
        }
    }
}

void noteObstacles(Dump& dump, const game::ObstacleField& field) {
    for (const game::Obstacle& o : field.items()) {
        if (!o.live) {
            continue;
        }
        const int metre = metreOf(o.position.z);
        Row& row = dump.rows[metre];
        const game::ObstacleSpec& spec = field.specOf(o);
        char& cell = row.lanes[game::laneIndex(o.lane)];
        const bool fresh = cell == '.' || cell == '^';
        if (fresh) {
            cell = game::cellGlyph(spec.cellKind);
            ++dump.pieces;
            ++dump.piecesByAsset[spec.asset != nullptr ? spec.asset->name : "?"];
        }
    }
}

/** Runs the spawner the way Game::update does, from the start line to `meters`. */
Dump replay(game::Generator& generator, game::ObstacleField& field,
            const game::DifficultyTuning& curve, std::uint32_t seed, int meters) {
    Dump dump;
    game::Track track;
    generator.reset(seed);
    track.reset(generator);
    field.reset(seed);
    field.fill(track.chunks(), curve.baseSpeed, curve.progressAt(0.0F), curve.densityAt(0.0F));
    noteSlots(dump, track.chunks(), curve.baseSpeed);
    noteObstacles(dump, field);

    float z = 0.0F;
    while (-z < static_cast<float>(meters)) {
        const float distance = -z;
        const float speed = curve.speedAt(distance);
        const float advance = speed * kDt;
        const int steps = std::max(1, static_cast<int>(std::ceil(advance / kMaxStep)));
        for (int i = 0; i < steps; ++i) {
            z -= advance / static_cast<float>(steps);
            track.update(z, generator);
            field.fill(track.chunks(), speed, curve.progressAt(-z), curve.densityAt(-z));
            noteSlots(dump, track.chunks(), speed);
            noteObstacles(dump, field);
            field.tick(z);
        }
    }
    return dump;
}

/** The glyph row for a metre, or an empty one. */
Row rowAt(const Dump& dump, int metre) {
    const auto it = dump.rows.find(metre);
    return it == dump.rows.end() ? Row{} : it->second;
}

bool blocked(const Row& row) {
    return std::ranges::any_of(row.lanes, [](char c) { return c != '.' && c != '^'; });
}

void printHeader(std::ostream& out, const Options& options, const game::GameTuning& tuning) {
    const game::DifficultyTuning& d = tuning.difficulty;
    const game::SpawnTuning& s = tuning.spawn;
    out << "trackdump: seed " << options.seed << ", " << options.meters << " m, tuning "
        << options.tuning.value_or(options.assets / "tuning.txt").string() << "\n";
    out << "speed " << d.baseSpeed << " -> " << d.maxSpeed << " m/s over " << d.rampDistance
        << " m; density " << d.obstacleDensityStart << " -> " << d.obstacleDensityEnd
        << "; opening " << s.openingMeters << " m; difficulty window " << s.difficultyWindow
        << "\n";
    out << "patterns (weight@difficulty, gap in seconds, rows near to far), " << s.patterns.count
        << " in the set:\n";
    for (std::size_t i = 0; i < s.patterns.count; ++i) {
        const game::Pattern& p = s.patterns.items[i];
        out << "  " << i << ": " << p.weight << "@" << p.difficulty << " gap " << p.gapSeconds
            << "s";
        for (std::size_t r = 0; r < p.rowCount; ++r) {
            out << " ";
            for (const game::CellKind kind : p.rows[r]) {
                out << game::cellGlyph(kind);
            }
        }
        out << "\n";
    }
    out << "legend: . free  J jump kind  D dodge kind  ^ ramp and margin (nothing spawns)\n";
    out << "lanes:  -1  0 +1\n\n";
}

void printGrid(std::ostream& out, const Dump& dump, int meters) {
    for (int metre = 0; metre < meters; ++metre) {
        if (const auto slot = dump.slots.find(metre); slot != dump.slots.end()) {
            out << std::defaultfloat << std::setprecision(3) << "--- " << std::setw(4) << metre
                << " m  " << slot->second.name << "  light " << slot->second.lightLevel;
            if (slot->second.exitY != 0.0F) {
                out << "  exit " << std::showpos << slot->second.exitY << std::noshowpos;
            }
            out << "  speed " << std::fixed << std::setprecision(1) << slot->second.speed
                << std::defaultfloat << "\n";
        }
        const Row row = rowAt(dump, metre);
        out << std::setw(4) << metre << " | " << row.lanes[0] << "  " << row.lanes[1] << "  "
            << row.lanes[2] << " |\n";
    }
}

void printStats(std::ostream& out, const Dump& dump, const game::GameTuning& tuning, int meters) {
    // An event is a run of consecutive blocked rows: one pattern, or two that touch.
    int events = 0;
    int centreBlocked = 0;
    int centreDodge = 0;
    int centreJump = 0;
    int bothSides = 0;
    std::vector<int> gaps;
    int lastEventEnd = -1;
    bool inEvent = false;
    for (int metre = 0; metre < meters; ++metre) {
        const Row row = rowAt(dump, metre);
        const bool hit = blocked(row);
        if (hit && !inEvent) {
            ++events;
            if (lastEventEnd >= 0) {
                gaps.push_back(metre - lastEventEnd - 1);
            }
        }
        if (!hit && inEvent) {
            lastEventEnd = metre - 1;
        }
        inEvent = hit;
        const char centre = row.lanes[1];
        if (centre != '.' && centre != '^') {
            ++centreBlocked;
            if (centre == 'D') {
                ++centreDodge;
            } else {
                ++centreJump;
            }
        }
        if (row.lanes[0] != '.' && row.lanes[0] != '^' && row.lanes[2] != '.' &&
            row.lanes[2] != '^' && (centre == '.' || centre == '^')) {
            ++bothSides;
        }
    }
    const int span = meters - static_cast<int>(tuning.spawn.openingMeters);
    out << "\nstats over " << meters << " m (" << span << " m past the opening)\n";
    out << "  pieces " << dump.pieces << ", events " << events << " (" << std::fixed
        << std::setprecision(1)
        << (span > 0 ? 100.0F * static_cast<float>(events) / static_cast<float>(span) : 0.0F)
        << " per 100 m)\n";
    if (!gaps.empty()) {
        std::ranges::sort(gaps);
        const int sum = std::accumulate(gaps.begin(), gaps.end(), 0);
        out << "  free metres between events: min " << gaps.front() << ", median "
            << gaps[gaps.size() / 2] << ", mean " << std::setprecision(1)
            << static_cast<float>(sum) / static_cast<float>(gaps.size()) << ", max " << gaps.back()
            << "\n";
    }
    out << "  centre lane blocked on " << centreBlocked << " rows: " << centreDodge << " dodge, "
        << centreJump << " jump\n";
    out << "  both outer lanes blocked with the centre open: " << bothSides << " rows\n";
    out << "  pieces by asset:";
    for (const auto& [name, count] : dump.piecesByAsset) {
        out << " " << name << " " << count;
    }
    out << std::defaultfloat << "\n";
}

int run(std::span<const char* const> args) {
    const Options options = parseArgs(args);
    if (!options.error.empty()) {
        std::cerr << options.error << "\n" << kUsage;
        return 2;
    }

    // Like the game: the asset root's tuning.txt unless --tuning names another file.
    const std::filesystem::path tuningPath = options.tuning.value_or(options.assets / "tuning.txt");
    const std::optional<game::GameTuning> loaded = game::loadTuning(tuningPath);
    if (!loaded) {
        return 1; // loadTuning printed the reason
    }
    const game::GameTuning& tuning = *loaded;

    game::Kit kit;
    if (!kit.load(options.assets / "kit.txt")) {
        return 1; // Kit::load printed the reason
    }
    game::ChunkLibrary library;
    if (!library.loadDirectory(options.assets / "chunks")) {
        return 1; // loadDirectory printed the reason
    }
    if (library.resolveAssets(kit) > 0) {
        return 1; // resolveAssets printed each one
    }
    const std::vector<const game::ChunkPrefab*> pool = library.withTag("kit");
    if (pool.empty()) {
        std::cerr << "trackdump: no chunk tagged kit under " << (options.assets / "chunks").string()
                  << "\n";
        return 1;
    }
    std::optional<game::ObstacleField> field =
        game::ObstacleField::create(kit, tuning.spawn, tuning.player.maxJumpTop(), options.seed);
    if (!field) {
        return 1; // ObstacleField::create printed the reason
    }
    game::Generator generator(pool, options.seed, tuning.generator);

    const Dump dump = replay(generator, *field, tuning.difficulty, options.seed, options.meters);

    std::ofstream file;
    if (options.out) {
        file.open(*options.out);
        if (!file) {
            std::cerr << options.out->string() << ": cannot open for writing\n";
            return 1;
        }
    }
    std::ostream& out = options.out ? file : std::cout;
    printHeader(out, options, tuning);
    printGrid(out, dump, options.meters);
    printStats(out, dump, tuning, options.meters);
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    const std::span<const char* const> args(argv + 1,
                                            argc > 0 ? static_cast<std::size_t>(argc - 1) : 0);
    return run(args);
}

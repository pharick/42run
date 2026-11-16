#include "game/play/pattern.hpp"

namespace game {

bool parsePatternRow(std::string_view token, PatternRow& out) noexcept {
    if (token.size() != out.size()) {
        return false;
    }
    PatternRow row{};
    for (std::size_t i = 0; i < row.size(); ++i) {
        switch (token[i]) {
        case '.':
            row[i] = CellKind::Free;
            break;
        case 'j':
            row[i] = CellKind::Hop;
            break;
        case 'J':
            row[i] = CellKind::Hurdle;
            break;
        case 'D':
            row[i] = CellKind::Dodge;
            break;
        default:
            return false;
        }
    }
    out = row;
    return true;
}

bool hasPassableLane(const Pattern& pattern) noexcept {
    for (std::size_t lane = 0; lane < kLaneCount; ++lane) {
        bool passable = true;
        for (std::size_t r = 0; r < pattern.rowCount && passable; ++r) {
            passable = pattern.rows[r][lane] != CellKind::Dodge;
        }
        if (passable) {
            return true;
        }
    }
    return false;
}

bool placesNothing(const Pattern& pattern) noexcept {
    for (std::size_t r = 0; r < pattern.rowCount; ++r) {
        for (const CellKind kind : pattern.rows[r]) {
            if (kind != CellKind::Free) {
                return false;
            }
        }
    }
    return true;
}

char cellGlyph(CellKind kind) noexcept {
    switch (kind) {
    case CellKind::Hop:
        return 'j';
    case CellKind::Hurdle:
        return 'J';
    case CellKind::Dodge:
        return 'D';
    case CellKind::Free:
        break;
    }
    return '.';
}

} // namespace game

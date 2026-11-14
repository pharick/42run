#pragma once

#include <string_view>

namespace game {

inline constexpr std::string_view kKitTag{"kit"};         // kit chunks
inline constexpr std::string_view kStartTag{"start"};     // may open a run
inline constexpr std::string_view kFeatureTag{"feature"}; // never two in a row
inline constexpr std::string_view kOutdoorTag{"outdoor"}; // outdoor obstacle kinds

} // namespace game

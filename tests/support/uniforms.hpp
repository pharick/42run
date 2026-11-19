// The uniform names of the four shader programs and the locations the fake GL tables hand out
// for them: support/fake_gl.hpp, support/renderer_fake.hpp and support/ui_capture.hpp all answer
// GetUniformLocation from here. One numbering for every program: the names do not collide, so a
// location names its uniform whichever program is current.
//
// Usage: a fake's GetUniformLocation returns `uniforms::sceneLocation(name)`, or
// `uniforms::location(name)` when it knows the interface program too; a test compares a recorded
// location with a constant, `uniforms::kLocFogStart`.
#pragma once

#include "engine/gl/gl.hpp" // IWYU pragma: keep (GLint, from the Khronos header behind it)

#include <array>
#include <cstddef>
#include <string_view>
#include <utility>

namespace uniforms {

// objects.vert / objects.frag and sky.vert / sky.frag.
inline constexpr GLint kLocPalette{0};
inline constexpr GLint kLocViewProjection{1};
inline constexpr GLint kLocLightDirection{2};
inline constexpr GLint kLocModel{3};
inline constexpr GLint kLocNormal{4};
inline constexpr GLint kLocEmissiveLightMask{5};
inline constexpr GLint kLocBrightnessZones{6};
inline constexpr GLint kLocBrightnessZoneCount{7};
inline constexpr GLint kLocPointLightPositions{8};
inline constexpr GLint kLocPointLightColors{9};
inline constexpr GLint kLocPointLightCount{10};
inline constexpr GLint kLocCameraPosition{11};
inline constexpr GLint kLocFogColor{12};
inline constexpr GLint kLocFogStart{13};
inline constexpr GLint kLocFogEnd{14};
inline constexpr GLint kLocInverseViewProjection{15};
inline constexpr GLint kLocSkyZenith{16};
inline constexpr GLint kLocSkyHorizon{17};
inline constexpr GLint kLocSkyGround{18};
// post.frag (M4.6).
inline constexpr GLint kLocScene{19};
inline constexpr GLint kLocVignette{20};
inline constexpr GLint kLocSaturation{21};
inline constexpr GLint kLocContrast{22};
inline constexpr GLint kLocTint{23};
// post.frag's outline (M4.6c).
inline constexpr GLint kLocDepth{24};
inline constexpr GLint kLocNear{25};
inline constexpr GLint kLocFar{26};
inline constexpr GLint kLocOutlineStart{27};
inline constexpr GLint kLocOutlineEnd{28};
inline constexpr GLint kLocOutlineStrength{29};
// ui.vert / ui.frag (M4.17a).
inline constexpr GLint kLocUiProjection{30};
inline constexpr GLint kLocUiRect{31};
inline constexpr GLint kLocUiFillLeft{32};
inline constexpr GLint kLocUiFillRight{33};
inline constexpr GLint kLocUiBorder{34};
inline constexpr GLint kLocUiCut{35};
inline constexpr GLint kLocUiBorderWidth{36};
inline constexpr GLint kLocUiRadius{37};
inline constexpr GLint kLocUiPixel{38};
// The glyph mode (M4.17b).
inline constexpr GLint kLocUiFontMap{39};
inline constexpr GLint kLocUiSource{40};
inline constexpr GLint kLocUiCell{41};
inline constexpr GLint kLocUiSpread{42};
inline constexpr GLint kLocUiWeight{43};
// The picture mode (M4.18a).
inline constexpr GLint kLocUiPictureMap{44};
// sky.frag's skyline (M4.11b).
inline constexpr GLint kLocSkyline{45};
inline constexpr GLint kLocSkylineLights{46};
// post.frag's crease lines (M4.6f): the target's normal texture.
inline constexpr GLint kLocSceneNormal{47};

/** A uniform's name in the shader and its location here. */
using Entry = std::pair<std::string_view, GLint>;

/** The scene's programs: objects, sky and post. */
inline constexpr std::array<Entry, 33> kScene{{
    {"uPalette", kLocPalette},
    {"uEmissiveLightMask", kLocEmissiveLightMask},
    {"uViewProjectionMatrix", kLocViewProjection},
    {"uLightDirection", kLocLightDirection},
    {"uModelMatrix", kLocModel},
    {"uNormalMatrix", kLocNormal},
    {"uBrightnessZones", kLocBrightnessZones},
    {"uBrightnessZoneCount", kLocBrightnessZoneCount},
    {"uPointLightPositions", kLocPointLightPositions},
    {"uPointLightColors", kLocPointLightColors},
    {"uPointLightCount", kLocPointLightCount},
    {"uCameraPosition", kLocCameraPosition},
    {"uFogColor", kLocFogColor},
    {"uFogStart", kLocFogStart},
    {"uFogEnd", kLocFogEnd},
    {"uInverseViewProjectionMatrix", kLocInverseViewProjection},
    {"uSkyZenith", kLocSkyZenith},
    {"uSkyHorizon", kLocSkyHorizon},
    {"uSkyGround", kLocSkyGround},
    {"uSkyline", kLocSkyline},
    {"uSkylineLights", kLocSkylineLights},
    {"uScene", kLocScene},
    {"uVignette", kLocVignette},
    {"uSaturation", kLocSaturation},
    {"uContrast", kLocContrast},
    {"uTint", kLocTint},
    {"uDepth", kLocDepth},
    {"uNormal", kLocSceneNormal},
    {"uNear", kLocNear},
    {"uFar", kLocFar},
    {"uOutlineStart", kLocOutlineStart},
    {"uOutlineEnd", kLocOutlineEnd},
    {"uOutlineStrength", kLocOutlineStrength},
}};

/** The interface program's uniforms that go up once a frame. */
inline constexpr std::array<Entry, 5> kUiFrame{{
    {"uProjectionMatrix", kLocUiProjection},
    {"uPixel", kLocUiPixel},
    {"uFontMap", kLocUiFontMap},
    {"uSpread", kLocUiSpread},
    {"uPictureMap", kLocUiPictureMap},
}};

/** The interface program's uniforms that tell one quad from another. */
inline constexpr std::array<Entry, 10> kUiQuad{{
    {"uRect", kLocUiRect},
    {"uFillLeft", kLocUiFillLeft},
    {"uFillRight", kLocUiFillRight},
    {"uBorder", kLocUiBorder},
    {"uCut", kLocUiCut},
    {"uBorderWidth", kLocUiBorderWidth},
    {"uRadius", kLocUiRadius},
    {"uSource", kLocUiSource},
    {"uCell", kLocUiCell},
    {"uWeight", kLocUiWeight},
}};

/** The location of `name` in `table`, or -1, a driver's answer for a name it does not know. */
template <std::size_t N>
[[nodiscard]] constexpr GLint find(const std::array<Entry, N>& table,
                                   std::string_view name) noexcept {
    for (const Entry& entry : table) {
        if (entry.first == name) {
            return entry.second;
        }
    }
    return -1;
}

/** A name of the objects, sky or post program; -1 for the interface's and for unknown names. */
[[nodiscard]] constexpr GLint sceneLocation(std::string_view name) noexcept {
    return find(kScene, name);
}

/** One of the interface's per-quad names; -1 for every other name. */
[[nodiscard]] constexpr GLint uiQuadLocation(std::string_view name) noexcept {
    return find(kUiQuad, name);
}

/** A name of any of the four programs; -1 for unknown names. */
[[nodiscard]] constexpr GLint location(std::string_view name) noexcept {
    if (const GLint scene = find(kScene, name); scene >= 0) {
        return scene;
    }
    if (const GLint frame = find(kUiFrame, name); frame >= 0) {
        return frame;
    }
    return find(kUiQuad, name);
}

} // namespace uniforms

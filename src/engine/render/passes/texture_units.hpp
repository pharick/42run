#pragma once

namespace engine {

/**
 * The texture units of a frame, one per sampler across all passes, so no pass reads what
 * another left bound. A sampler uniform and the bind of its texture name the same constant.
 */
inline constexpr int kPaletteTextureUnit{0};
inline constexpr int kEmissiveLightMaskTextureUnit{1};
inline constexpr int kSceneColorTextureUnit{2}; // the off-screen target's color
inline constexpr int kSceneDepthTextureUnit{3}; // the off-screen target's depth
inline constexpr int kUiFontMapTextureUnit{4};
inline constexpr int kUiPictureMapTextureUnit{5};
inline constexpr int kSkylineTextureUnit{6};     // the sky pass' skyline mask
inline constexpr int kSceneNormalTextureUnit{7}; // the off-screen target's normals

} // namespace engine

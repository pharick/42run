# The skyline picture (M4.11b)

`source.png` is the Bangkok skyline the game shows on the horizon. It was drawn by an image
generator on 2026-11-19 from the brief below. `tools/skyline.py` turns it into
`assets/images/skyline.bmp`, three masks the sky shader colours from the sky of the hour, so
the picture itself is never shown. The tool's head says how the strip is laid out.

What the tool needs from a picture, should it be redrawn:

- Three flat tones: white sky, a far row of buildings in mid gray, a near row in black.
- Everything stands on the bottom edge, and both ends are the same low, bare ground: the strip
  repeats round the horizon.
- The whole width is 90 degrees of horizon, so nothing may be taller than a sixth of the
  width, which is 15 degrees.
- Soft edges and thin light lines inside the black shapes are fine; the tool closes them.

Run `uv run tools/skyline.py` after replacing the picture, or `make assets`.

## The brief

Ask for the widest format the generator offers, 3:1 if it has one.

> A flat graphic silhouette of the Bangkok skyline as a long horizontal strip, seen straight
> on with no perspective, like a paper cut-out.
>
> **Exactly three flat tones, nothing else:** pure white (#FFFFFF) background, mid gray
> (#808080) for a far row of buildings, pure black (#000000) for a nearer row standing in
> front of it. No gradients, no shading, no texture, no outlines, no anti-aliased glow.
>
> **Style:** blocky and low-poly, straight edges and stepped, pixel-like profiles, to match a
> low-poly game. No fine detail: no windows, no cables, no antennas thinner than a building's
> edge.
>
> **Layout:** the skyline sits in the bottom third of the picture; the top two thirds are
> plain white. Every building stands on the bottom edge, which is one straight horizontal
> line with no ground, water or reflection. Heights vary: most buildings low, a few towers,
> the tallest reaching the top of that bottom third. Leave some gaps of open white between
> clusters. Both the left and the right end finish on low, flat rooftops of the same height.
>
> **Landmarks, as simple recognisable shapes:** the MahaNakhon tower with its pixelated,
> notched spiral; Baiyoke Tower II with its round top; the central prang of Wat Arun with
> four smaller prangs around it; Thai temple roofs with stacked gables and pointed finials;
> the Golden Mount's bell-shaped chedi; the inverted-Y pylon of the Rama VIII bridge without
> its cables. Put the temples in the black near row and most towers in the gray far row.
>
> **Not in the picture:** sky colours, clouds, sun, moon, stars, birds, trees, people, text,
> logos, a frame, a watermark.

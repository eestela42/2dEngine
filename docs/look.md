# The style of the image

Dark and realistic: dirt, grey stones, fog, colors of a film. Every number is a parameter (`look.*` in
`params.example.conf`) and is in the *Look* menu.

## Ground and blocks

Code: `Surface.hpp/.cpp` (makes the images), `shaders/block.glsl` (uses them), `LookRenderer.cpp` (OpenGL).

The images are not files. `surface_make` computes them when the game starts: one of dirt, one of stone, each with its
colors and its relief.

**Why they never repeat.** One image side by side with itself is easy to see from far. Here the ground is cut in
hexagons, and each one takes the image from another random place. Where hexagons meet, they are mixed.
The random comes from the position, so a place always looks the same. Damp zones much bigger than the image are added.

A block is made of bricks or of one stone, picked at random: `look.bricks` is the part of bricks.

## From light to color

The shaders compute with linear light: `to_linear` on each color read from an image, never `pow(..., 1/2.2)`.
The scene is drawn in a texture that can hold very bright values. Then `shaders/post` makes the final image:
exposure, film curve, saturation, contrast, dark corners, grain.

The fog counts the distance to the camera or to the player, the smaller one: zooming out does not hide the player.

## Characters, guns

Code: `Parts.hpp/.cpp` (makes a shape from its parts), `EntityRenderer.cpp` (draws them).
The parts are in `EntityModels.cpp` (enemies, bomb, bullet), `PlayerModel.cpp` and `GunList.cpp`.

A model is a list of parts: a box, how round it is, its material. The materials are squares of one image, made by
`surface_atlas`.

**Add a material:** a name in `e_material` (`Surface.hpp`) and its case in `surface_atlas`.

## A new shader

`#include "../look.glsl"`, end with `add_fog(color, position)`, and call `look_send` before drawing.
Do not convert the color for the screen, `shaders/post` does it.

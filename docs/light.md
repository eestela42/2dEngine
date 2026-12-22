# What is drawn, and its light

## Culling

Code: `Frustum.hpp/.cpp`, `Bounds.hpp`.

What the camera sees is the space between 6 planes. Each chunk mesh has a box around it, each entity a sphere:
entirely behind one plane, it is not drawn.

*Freeze culling* in the menu keeps the planes where they are: move the camera to see what is not drawn.

## The sun

Code: `Sun.hpp/.cpp` (maths), `ShadowMap.hpp/.cpp` (OpenGL), `shaders/sun.glsl` (the light of a pixel).

The scene is drawn from the sun first, keeping only the depth: this is a shadow map. A pixel is in the shadow if
the map has something closer to the sun in front of it.

One map for all that the camera sees would be too blurry near the camera. So the view is cut in 4 slices, from the
closest to the furthest, with one map each.

| setting | where |
|---|---|
| direction, height, strength, ambient light | *Sun* menu, `sun.*` in `params.conf`, defaults in `t_sun` |
| shadow distance | the same. 0: everything the camera sees |
| size of the maps | `sun.shadow_map_size` in `params.conf`. 4096 takes 256 MB on the GPU, 2048 takes 64 MB |

**Light a new shader with the sun:** `#include "../sun.glsl"`, multiply the color by
`sunlight(position, normal)`, and call `sun_send` before drawing. (`#include` is not GLSL: `Shader.cpp` does it.)

**Give a shadow to something new:** draw it in `Game::drawShadows` too.

## Not done

- small lights (lamps): the plan is to store their light in the blocks, one shadow map per lamp would be too slow
- the gas receives light but casts no shadow

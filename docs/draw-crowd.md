# Drawing a million monsters

Code: `CrowdPoses.hpp/.cpp` (numbers, tested), `CrowdRenderer.hpp/.cpp` and `Impostors.hpp/.cpp` (OpenGL),
`shaders/entity_cull` (who is drawn), `shaders/entity` (the models), `shaders/impostor` (far away).

**1,000,000 walkers: 285 to 450 frames per second on the RTX 4070 SUPER, 5.3 ms for the slowest frame.** It was 1 to 16.
Only the drawing: no simulation, no blocks, no gas in this measure.

## How it works

| who | when | what |
|---|---|---|
| CPU | once per tick | copies the poses of the snapshot, 16 bytes each, on 4 threads (3 ms for a million) |
| GPU, `entity_cull` | once per frame | for each entity: where it is between the two ticks, who sees it, with which detail |
| GPU | for the camera and each shadow map | draws the lists that the pass above made |

The CPU never knows how many are drawn: the lists and their lengths stay on the GPU (`glMultiDrawElementsIndirect`).
The number in the menu is read some frames later, nobody waits for it.

**The detail** follows the height on the screen, or in the shadow map:

| detail | camera | shadow map | triangles |
|---|---|---|---|
| the model | 40 pixels or more | 120 or more | 1,644 |
| each part is a box | 14 to 40 | 40 to 120 | 252 |
| a picture of the model | less than 14 | less than 40 | 2 |

The pictures are taken when the game starts: 16 sides, 7 heights of the view, 9 moments of a step. Each pixel has its material,
its normal and its depth, so the legs still move, and the light, the shadows, the flash and the fog are the usual ones.

**Not drawn, because nobody can see it:**
- out of the view, like before
- in the fog: less than 1/4096 of its color would go through
- a shadow that falls where the camera does not look, or that a sharper map already shows entirely (4 times fewer near the player)

## The monsters are already on the GPU

The simulation in compute shaders writes the same poses. Then nothing is copied:

```cpp
crowd_renderer_use(&crowd, MODEL_WALKER, poses_before, poses_now, slots);	// at each tick, before crowd_renderer_update
```

A scale of 0 is an empty slot. With an empty slot in the tick before, the walker is new: it is not blended.
The bombs and the bullets still come from the snapshot. The rest is the same code, and the pictures are the same.
This was tried with made-up buffers (`--on-gpu`), not with the real simulation yet.

## The measure

```
make bench-draw                                     NVIDIA
make bench-draw ARGS="--gpu AMD 100000"             the other card, one size
make bench-draw ARGS="--on-gpu 1000000"             the poses are already on the GPU
make bench-draw ARGS="--out DIR --ref OTHER"        pictures, compared with the ones of another run
```

No window: EGL without a surface, 1440 x 900, 4 shadow maps of 4096. 0.7 walker per block, in random order, a new tick every 3 frames.
Cameras: *near* is the game (11 blocks, its fog). The others have nearly no fog: *horizon* is low, *far* is at 250 blocks,
*all* is at 1,700 blocks and shows everybody.

RTX 4070 SUPER, ms per frame. Nothing else on the card (0 to 2% before each run), load of the machine 1 to 5 for 16 threads.

| walkers | camera | before | **now** | slowest | on the GPU | cull | shadows | main |
|---|---|---|---|---|---|---|---|---|
| 10,000 | near | 4.7 | **1.0** | 2.0 | | 0.1 | 0.5 | 0.1 |
| | horizon | 10.9 | **1.2** | 1.8 | | 0.0 | 0.6 | 0.5 |
| | far | 28 | **0.9** | 1.7 | | 0.5 | 0.1 | 0.0 |
| | all | 26 | **0.8** | 1.6 | | 0.6 | 0.1 | 0.0 |
| 100,000 | near | 7.2 | **1.0** | 1.8 | | 0.0 | 0.5 | 0.1 |
| | horizon | 58 | **1.8** | 2.4 | | 0.0 | 0.7 | 0.9 |
| | far | 225 | **1.0** | 1.8 | | 0.3 | 0.3 | 0.1 |
| | all | 257 | **0.9** | 1.5 | | 0.5 | 0.2 | 0.1 |
| 1,000,000 | near | 63 | **2.2** | 4.9 | 1.0 | 0.1 | 0.5 | 0.1 |
| | horizon | 375 | **2.9** | 4.7 | 2.5 | 0.3 | 1.0 | 1.1 |
| | far | 1,136 | **2.6** | 5.2 | 1.7 | 0.4 | 0.7 | 0.5 |
| | all | not tried | **3.5** | 4.7 | 2.9 | 1.3 | 1.3 | 0.8 |

"Before" is short: 6 frames (3 for a million). *all* with a million was not tried before: about 2.5 s per frame from the
line above, and Windows restarts a card that does not answer for 2 s. The card slows its clock down when it has little to do,
so the smallest numbers are not exact.

AMD (inside of the Ryzen 7 7700X, 2 cores), ms per frame, 12 frames:

| walkers | camera | before | **now** | now, in the order of the places |
|---|---|---|---|---|
| 10,000 | near | 89 | **26** | |
| | horizon | 125 | **32** | |
| | far | 182 | **17** | |
| 100,000 | near | | **27** | |
| | horizon | | **45** | |
| | far | | **70** | |
| 1,000,000 | near | | **30** | 18 |
| | horizon | | **91** | 39 |
| | far | | **201** | 32 |
| | all | | **157** | 28 |

60 frames per second are **not** reached there, except with few walkers seen from far. With 10,000 near, only 353 are drawn:
most of the time is the ground, and the shadow maps (`sun.shadow_map_size = 2048` should help, not measured).

**The order matters on AMD.** When walkers that are close in the world are close in the buffers, the GPU reads the same part of
the shadow maps for many pixels. On NVIDIA it changes little.

## Are the pictures the same ?

Each case is compared with the old renderer, same moment. Difference of the colors, 0 to 255:

| camera | mean | pixels that changed (more than 8) |
|---|---|---|
| near | 0.7 to 0.8 | 2.0 to 2.5% |
| horizon | 1.3 to 1.5 | 3.8 to 4.9% |
| far, 100,000 | 4.6 | 18% |
| far, 1,000,000 | 6.5 | 25% |

- *near*: the size of a walker is now in 8 bits (steps of 1/64), so an edge can move by a pixel.
  With exact sizes it was 0.06 and 0.1%.
- *far*: walkers of 3 to 9 pixels, the pixels are not the same ones but the crowd is. The mean color changes by less than 1%.
- on the horizon, the furthest rows have a bit less contrast (deviation 19 in place of 21)
- compared by eye on still pictures. The change of detail while moving was not watched in the game.

## What we learned

- **`GL_DYNAMIC_DRAW` is a trap for a buffer that a shader writes**: Mesa (d3d12) keeps it in the memory of the CPU.
  The cull took 200 ms with it, 2 ms with `GL_STATIC_DRAW`.
- **`discard` is not free**, even when it never happens: near on AMD, the entities took half of the time without it.
  Only the bodies dissolve, so they kept it in their own shaders (`shaders/ragdoll`).
- a mean of 3x3 reads in a shadow map is the same as 4 reads at the right places
- the empty pixels around a picture cost as much as the others: its square only covers what is not empty
- `glQueryCounter(GL_TIMESTAMP)` gives 0 on NVIDIA here, `GL_TIME_ELAPSED` works

## Change something

- **when the detail changes**: `CAMERA_FULL`... at the top of `CrowdPoses.cpp`
- **a new model**: like before ([entities.md](entities.md)), its boxes are made alone. For pictures of it: they are only made for the
  walker, `crowd_renderer_create`
- **make somebody alive dissolve**: a part of the pose must say how much, and its shaders need `ragdoll/dissolve.glsl`

## Not done

- far from the camera (1,000 blocks and more), the depth is not exact enough and the ground hides the walkers. It was already so:
  the near plane of the game is at 0.1. The fog hides it. *all* uses 10
- somebody behind many others is still drawn

## The dead

`MODEL_BODY` is a walker that leans around its feet (`split_lean` in `shaders/entity/pose.glsl`, `lean` in `animation.glsl`).
The pictures only show a standing walker: `shaders/impostor/lean.glsl` turns the eye the other way, chooses the picture as usual, and turns the
square and its normals back. See [million.md](million.md) for where they come from.

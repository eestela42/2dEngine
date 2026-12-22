# How the engine works

| page | what is in it |
|---|---|
| this page | commands, controls, threads, what happens in a frame |
| [entities.md](entities.md) | the ECS: walkers, bombs, bullets |
| [player.md](player.md) | the character, its animations, the guns |
| [light.md](light.md) | culling, the sun and its shadows |
| [gas.md](gas.md) | smoke, fire, dust, clouds |
| [../tests/README.md](../tests/README.md) | how to write a test |

The details of a module are at the top of its `.hpp`. These pages say how the modules work together.

## Commands

```
make && ./ft_miencraft                 the game
make headless-run TIME=5               the same world without a window, logs in headless/
make test                              every test, without a window
make test T=guns                       only the tests with "guns" in their name
make test SAN=address                  with the memory checker
```

The starting conditions (seed, number of walkers, look of the player...) are read from `params.conf`
if there is one. `params.example.conf` lists them all.

## Controls

| key | with the cursor | in the free camera (Left Alt) |
|---|---|---|
| W A S D | walk | fly |
| Left Shift | sprint | faster |
| left click | shoot at the cursor | |
| R | reload | |
| mouse wheel | change gun | zoom |
| Space / Left Ctrl | zoom in / out | up / down |
| B | put a bomb under the feet | the same |
| E | remove the blocks in a cross around the player | the same |
| Q | walk alone | fly alone |

The keys of the keyboard are linked to actions in `InputHandler::MapKeys`.

## Threads

| thread | does | gives its result with |
|---|---|---|
| main | input, player, everything OpenGL | |
| chunks (`ChunkInstanciator::update`) | makes the chunks and their meshes | queues of meshes, read by `Game::manageVAO` |
| ECS (`ecs_run`) | 20 ticks per second: walkers, bombs, bullets | snapshots, read by `ecs_read_snapshot` |

Only the main thread may call OpenGL.
The main thread never touches the entities: it sends orders (`ecs_send_...`) and draws snapshots.

## A frame

`Game::Loop`, in this order:

1. the menu (ImGui)
2. aim under the cursor, then the keys: the player moves and shoots
3. the camera, and what it sees (the frustum)
4. the body of the character
5. new chunk meshes go to the GPU
6. the 4 shadow maps, seen from the sun
7. the sky, the chunks, the entities, the player
8. the gas, last because we see through it
9. the image is copied to the window, with the menu over it

## Axes

`x` and `z` are the ground, `y` is up. Two exceptions:
- the ECS is a top view: its `position.y` is the `z` of the world
- a chunk stores its height in `z` (`chunk_to_world` in `Bounds.hpp`)

## Two builds of the same code

`-DHEADLESS` removes everything that needs a window or OpenGL. This is why a subject is often cut in two:

| maths, tested | OpenGL |
|---|---|
| `Sun` | `ShadowMap` |
| `Gas` | `GasRenderer` |
| `PlayerAnimation`, `Guns` | `EntityRenderer` |

A new `Game/*.cpp` without OpenGL has to be added to `HEADLESS_SRCS` in the `Makefile`.
Two shader files, `shaders/gas/ball.glsl` and `shaders/entity/animation.glsl`, are also compiled in C++ by the
tests: they only use what exists in glm, and their numbers end with `f`.

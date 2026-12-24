# How the engine works

| page | what is in it |
|---|---|
| this page | commands, controls, threads, what happens in a frame |
| [entities.md](entities.md) | the ECS: walkers, bombs, bullets, bodies of the dead |
| [crowd.md](crowd.md) | many bodies that push each other: sorted by block, on several threads |
| [million.md](million.md) | the goal of a million monsters: how it is measured, where we are |
| [draw-crowd.md](draw-crowd.md) | drawing a million monsters: details, pictures, what is not drawn, times |
| [pathfinding.md](pathfinding.md) | how the monsters find the player: the two ways, compared |
| [player.md](player.md) | the character, its animations, the guns |
| [light.md](light.md) | culling, the sun and its shadows |
| [look.md](look.md) | the ground, the stones, the fog, the colors |
| [gas.md](gas.md) | smoke, fire, dust, clouds |
| [gpu.md](gpu.md) | the crowd in compute shaders: a prototype, its times, what it needs |
| [../tests/README.md](../tests/README.md) | how to write a test |
| [gpu-tests.md](gpu-tests.md) | the tests of the crowd on the GPU, and its known bugs |
| [stress-tests.md](stress-tests.md) | what must stay true when the ECS is optimized, and the measured limits |

What changed in the big updates, with their commits: [../update-saves](../update-saves/README.md).

The details of a module are at the top of its `.hpp`. These pages say how the modules work together.

## Commands

```
make && ./ft_miencraft                 the game
make headless-run TIME=5               the same world without a window, logs in headless/
make test                              every test, without a window
make test T=guns                       only the tests with "guns" in their name
make test SAN=address                  with the memory checker
make test-gpu                          the crowd on the GPU, needs a card
```

## Parameters

The game reads `params.conf` if there is one: start, guns, enemies, bomb, camera, sun, look, gas...
`params.example.conf` lists them all with their defaults. Copy only the lines to change:

```
guns.rifle.delay = 0.03
walkers.speed = 1 6
look.fog_color = 0.2 0.1 0.1
```

**Add a parameter:** a member in the settings struct of its part (`t_player_settings`, `t_sun`...), a line in `Params::fields()`, then `make params-example`.
The default is written there and nowhere else. The parts do not know `Params`: they receive their struct.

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
4. the body of the character, the bodies of the dead
5. new chunk meshes go to the GPU
6. the GPU finds which entities are seen, then the 4 shadow maps, seen from the sun
7. the sky, the chunks, the entities, the bodies, the player
8. the gas, last because we see through it
9. the final image: exposure, contrast, grain... then the menu over it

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
| `PlayerAnimation`, `Skeleton`, `Ragdoll`, `Guns`, `GunList`, `Parts`, the models | `EntityRenderer` |
| `CrowdPoses` | `CrowdRenderer`, `Impostors` |
| `Surface`, `Look` | `LookRenderer` |

A new file is in both builds. If it uses OpenGL, GLFW or ImGui, add it to `GRAPHICS_SRCS` in the `Makefile`.
Some shader files (`gas/ball`, `entity/pose`, `entity_cull/view`, `player/bones`, `look`, `sun`, `block`, `post/grade`) are also compiled in C++ by the
tests: they only use what exists in glm, and their numbers end with `f`.

# The crowd on the GPU

The walkers and the bullets in OpenGL 4.5 compute shaders: `includes/classes/Gpu/GpuCrowd.hpp`, `shaders/crowd/`.
`bench/gpu/` runs the war of [million.md](million.md) with them, without a window.

## How the engine uses it

`gpu_crowd_create(ecs, ...)` takes the walkers of the ECS and becomes its **driver** (`t_driver` in `ECS.hpp`).
Nothing changes for who uses the ECS: the same `ecs_send_...`, `ecs_tick` and snapshot.

| who | does what |
|---|---|
| the ECS, on the CPU | orders, bombs, digging, flow field, cache of the chunks, snapshot |
| the driver, on the GPU | walkers, bullets, deaths and impacts (given back to the snapshot) |

- `ecs_tick` must be called by the thread that has the OpenGL context, not by `ecs_run`.
- The GPU knows a square of chunks around the player. A chunk keeps its slot when the player moves (its place modulo the
  size of the square), so only the new chunks and the dug ones are sent.
- Walkers out of the square wait, as in a chunk that is not loaded. `make bench-gpu ARGS=check` compares this with the CPU too.
- No good GPU: `gpu_crowd_create` returns NULL and the ECS does everything.
The engine does not use it.

**1,000,000 walkers take 2.1 ms per tick on the RTX 4070 SUPER (470 ticks per second), 2.3 ms for 95% of the ticks.**
The goal was 10 ms. The crowd is as good as the one of the CPU, with 8 pushes instead of 4.

```
make bench-gpu                                     the times, NVIDIA
make bench-gpu ARGS="--gpu AMD 65536"              the other card, one size
make bench-gpu ARGS="--sync"                       waits for the GPU at each tick
make bench-gpu ARGS="check --ticks 100 65536"      next to the ECS of the CPU
make bench-gpu ARGS="sweep --ticks 600 16384"      the ways to push, compared
make bench-gpu ARGS="driver --gpu AMD"             the problems of the driver
```

## Without a window

EGL "surfaceless" gives a 4.6 core context with no surface at all. It works on both cards. `GL_RENDERER` is checked at each run:

| `MESA_D3D12_DEFAULT_ADAPTER_NAME` | `GL_RENDERER` |
|---|---|
| `NVIDIA` (what the benchmark asks) | D3D12 (NVIDIA GeForce RTX 4070 SUPER) |
| `AMD`, or nothing | D3D12 (AMD Radeon(TM) Graphics) |

Mesa prints "failed to open /dev/dri/...: Permission denied": it looks for a Linux driver first. Nothing is wrong.

## A tick

The CPU keeps what is small and what the world needs: orders, bombs, digging, the flow field.
The walkers never come back to it.

| pass | does | ECS |
|---|---|---|
| spawn | new walkers in the slots of the dead | `ecs_spawn_walkers` |
| walk | out of the walls, chooses its way, moves | `unstick`, `chase`, `move` |
| count, sum, scatter | sorts the walkers by cell (counting sort) | the grid |
| push x 8 | out of the neighbours | `push` |
| leave | back to their slots, and the explosions | `push`, `bomb` |
| bullet | flies through the grid | `bullet` |
| finish | turns, dies, animates, writes its pose | `rotate`, `health`, `animate`, snapshot |
| events | deaths and impacts go to the CPU | |

- A walker keeps its slot. Only a copy (place, radius, slot: 16 bytes) is sorted, for the pushes and the bullets.
- 16 storage buffers are used, all what a shader can have. One more needs two arrays in the same buffer.
- The events are read `delay` ticks later (1 by default, 3 in the benchmark), always the same: a run can be done again.
- A chunk of the ground is the 32 bytes of `t_tile_rows`. A dug chunk is sent alone.

## Times

Release build, 200 ticks after 20 of warm-up, 8 pushes, 3 runs. The card was nearly free: 0 to 5% before each run
(it had been at 84% earlier, see "with another program"). The means of the 3 runs are within 6% of each other.
In microseconds.

**A complete tick, CPU and GPU, without waiting for each one:**

| walkers | NVIDIA mean | 95% | ticks/s | AMD mean | 95% | ticks/s |
|---|---|---|---|---|---|---|
| 65,536 | 1,000 | 1,650 | 1,000 | 4,300 | 4,530 | 232 |
| 131,072 | | | | 8,560 | 8,920 | 117 |
| 262,144 | 990 | 1,610 | 1,010 | 16,800 | 17,600 | 60 |
| 1,000,000 | 2,120 | 2,240 | 471 | 63,700 | 65,200 | 16 |

Up to 262,144 the NVIDIA card waits for the CPU, mostly for the flow field.
Not every run is that quiet: 1 of 6 for the million had 95% at 4,200.
AMD is the small GPU inside of the Ryzen (60 to 100 ticks). One run of 65,536 was not counted: the card stopped for 130 ms several times,
for a reason that was not found.

**Each pass, NVIDIA, mean / 95%:**

| walkers | walk | count | sum | scatter | push x 8 | leave | bullet | finish | all |
|---|---|---|---|---|---|---|---|---|---|
| 65,536 | 15/25 | 5/6 | 30/31 | 10/11 | 81/86 | 8/8 | 185/210 | 5/5 | 340 |
| 262,144 | 28/41 | 13/19 | 59/60 | 35/36 | 267/276 | 25/26 | 204/215 | 12/13 | 645 |
| 1,000,000 | 287/297 | 79/81 | 155/156 | 319/319 | 825/852 | 103/106 | 323/335 | 127/129 | 2,220 |

**Each pass, AMD, mean:**

| walkers | walk | count | sum | scatter | push x 8 | leave | bullet | finish | all |
|---|---|---|---|---|---|---|---|---|---|
| 262,144 | 1,526 | 910 | 2,121 | 2,233 | 9,639 | 1,161 | 251 | 346 | 18,200 |
| 1,000,000 | 5,164 | 3,705 | 7,328 | 8,678 | 38,250 | 4,565 | 252 | 1,297 | 69,200 |

**The CPU side, for 1,000,000, mean / 95%:** flow field 590/1,220 (made again when the player changes block or a bomb digs),
bombs 2/5, sending the field and the dug chunks 32/66, reading the events 28/38.

**Reading everything back** (nobody needs it): 1,000,000 places (8 MB) 1.2 ms, poses (16 MB) 2.1 ms, and the GPU must be finished.

**With another program:** a second benchmark of a million walkers at the same time, card at 100%:
4.5 ms per tick, 95% 5.4 ms. Still under 10 ms, but a real game next to it was not measured.

**Later in the war:** 1,500 ticks, the crowd is on the player: 2.2 ms, 95% 2.3 ms.

**First tick:** 200 ms. The driver compiles the shaders at their first use: do it before the game starts.

### Can the timers be trusted ?

With `--sync` (`glFinish` at each tick), 1,000,000 walkers: the passes are 2.57 ms, the CPU side 1.16 ms, the clock on the wall 3.62 ms.
So yes on NVIDIA, to a few percents. On AMD the timers say 6 to 9% too much. `GL_TIMESTAMP` cannot be used at all, see below.
Waiting at each tick is slower (3.6 ms, not 2.1): the CPU and the GPU do not work at the same time, and the card slows its clock down.

## Is it right ?

**The rules.** Same walkers on both, no push, no guns: the distance between the walker of the CPU and the one of the GPU.

| | after 10 ticks | after 100 ticks |
|---|---|---|
| 16,384 | 99% under 0.00001 block | 99% under 0.00001, nobody further than 0.01 |
| 65,536 | the same | 83 walkers further than 0.01 (0.1%) |
| 262,144 | 47 walkers further than 0.01 | 2,700 (1%) |

In a corner the way is random, so some must go away. That it explains all of them was not checked.

**The whole war.** "deep": walkers that are more than 0.1 block inside of another one. A walker is 0.7 wide.

| | in a wall | NaN | mean overlap | max | deep | mean distance to the player | deaths |
|---|---|---|---|---|---|---|---|
| 16,384, 600 ticks, start | 2,321 | 0 | 0.233 | 0.695 | 58.4% | 62.07 | |
| CPU | 0 | 0 | 0.0314 | 0.451 | 6.3% | 47.80 | 23,198 |
| GPU | 0 | 0 | 0.0329 | 0.441 | 6.8% | 47.71 | 23,079 |
| 65,536, 100 ticks, CPU | 0 | 0 | 0.0255 | 0.401 | 3.6% | 113.84 | 996 |
| GPU | 0 | 0 | 0.0244 | 0.410 | 3.9% | 113.87 | 1,001 |
| 262,144, 60 ticks, CPU | 0 | 0 | 0.0227 | 0.407 | 3.2% | 242.00 | 249 |
| GPU | 0 | 0 | 0.0217 | 0.400 | 3.8% | 242.00 | 253 |
| 1,000,000, 220 ticks, GPU | 0 | 0 | 0.0209 | 0.457 | 3.5% | 467.46 | 2,830 |

There is no CPU line for a million: it is too slow. The density is the same as in the smaller ones.

**The same result each time.** The hash of the places is the same at each run of the same card, waiting or not.
It is different between the two cards: they do not round the same way. The pushes are added as integers for this, because a sum of floats
depends on the order and the order in a cell is luck.

### Pushing everybody at once

The CPU moves one pair after the other, and each one sees what the last one did. On the GPU everybody moves at once, from the
places of the last pass (Jacobi). 16,384 walkers, 600 ticks:

| pushes | strength | mean overlap | max | deep |
|---|---|---|---|---|
| CPU, 4 | | 0.0314 | 0.451 | 6.3% |
| 2 | 1 | 0.0682 | 0.589 | 21.4% |
| 4 | 1 | 0.0464 | 0.465 | 12.8% |
| 4, sorted again before each | 1 | 0.0477 | 0.486 | 13.3% |
| 4 | 0.7 | 0.0457 | 0.546 | 11.2% |
| 4 | 0.5 | 0.0526 | 0.542 | 14.2% |
| 4 | 1.5, mean of the pushes | 0.0576 | 0.523 | 13.8% |
| **8** | **1** | **0.0329** | **0.441** | **6.8%** |
| 8 | 0.7 | 0.0299 | 0.471 | 6.3% |
| 8 | 1.5, half mean | 0.0333 | 0.447 | 6.4% |
| 16 | 1.5, half mean | 0.0245 | 0.365 | 4.1% |

With 4 passes, twice more walkers are deep. With 8 it is the same as the CPU, for 0.4 ms more. The strength changes little.
Sorting again changes nothing: a walker does not go far in one tick.

## Problems of Mesa d3d12 (26.2.6)

| what | seen | done |
|---|---|---|
| **Shared memory is sometimes wrong on AMD**, even what an invocation wrote itself. `memoryBarrierShared` does not help | the grid was wrong in up to half of the ticks, walkers were lost or doubled. `ARGS="driver --gpu AMD"`: some wrong runs of 500, 0 without shared memory, 0 on NVIDIA | no `shared` anywhere. The sum costs 155 us and not 71 for a million on NVIDIA |
| `GL_TIMESTAMP` is always the same number on NVIDIA | the values are multiples of 2^37 ns (137 s), and of about 1 ms on AMD: what is left of the number in a 32 bits float | `GL_TIME_ELAPSED` |
| `glClearNamedBufferData` keeps the CPU for 3 ms for a million walkers | 4.4 ms per tick, 1.8 without it (4 pushes) | a small shader |
| A dispatch of more than about 2 s kills the context | AMD, a test with a long loop: after it, every number is wrong and `glGetError` says nothing | short passes |

Where the first one comes from (Mesa, the AMD driver, the card) is not known.

`precise` is also needed in `tiles_in_area`: without it the compiler changes the order of the additions, and 2 to 4 walkers of a million are
0.002 block inside of a wall for the CPU.

## The display

`Poses` (binding 5) and `PosesLast` (binding 6) are the last two ticks, the same slot in both, 16 bytes for each walker.
They change places at each tick. The vertex shader can read them with `gl_InstanceID`, in the place of `iPlace` and `iAnim`:

```glsl
struct Pose { vec2 pos; uint angles; uint looks; };

vec2 angles = unpackSnorm2x16(pose.angles) * PI;	// yaw, walk phase
vec4 looks = unpackUnorm4x8(pose.looks);			// swing, flash, scale / 4, height / 4
```

- The context that draws must be the one that computes, or share its buffers with it. OpenGL is only for the main thread today.
- A free slot has a scale of 0. For the frustum: a pass that writes the visible slots, then `glDrawArraysIndirect`.
- Bullets have their own buffer, and no pose yet. The bombs are on the CPU.
- Drawing was not tried. A million bodies cost much more than a tick: they need a simpler model when they are far.

## What is hard to port

| | why | here |
|---|---|---|
| random | no order between the invocations, so no single sequence | a hash of the slot, the tick, and why. Not the numbers of the CPU |
| bullets | the second one must know who the first one killed | one invocation for all the bullets, in order: 320 us. All at once: 5 us, but who hits first is luck, so the end of the war changes. Both are there (`--parallel-bullets`) |
| events | the CPU sees them 3 ticks later: 0.15 s at 20 ticks per second | right for the blood and the sounds. If it is too much for the bodies, wait 1 tick only |
| digging | the world is on the CPU, and the bombs too | bombs stay on the CPU, the dug chunks are sent |
| loaded chunks | done: a square of chunks that follows the player | at most 63 chunks in each direction (`TILES_CACHE`) |
| flow field | one block after the other, by distance | on the CPU, 1.2 ms when it changes |
| other entities | everything here is a walker | the drag is not there: it is 0 for the walkers |
| tests | they read the arrays of the ECS, in a build without OpenGL | keep the ECS of the CPU as the reference, and compare as `check` does. It needs a GPU on the machine |

## Found in the engine, and fixed on both sides

- **Further than the flow field, a walker that touched a stone stopped there.** Nearly everybody is that far with a million.
  With the fix they keep walking: 0.42% of the million are deep in another one after 220 ticks, and not 3.5%. The time is the same (2.2 ms).
  The rules are also closer to the CPU: with 16,384 walkers and no push, nobody is further than 0.01 block after 100 ticks.
- **A bullet could hit somebody twice, or miss who took the slot of a dead.** `Health.birth` is a number that is never used again,
  and the bullet remembers it. To have room for it in 16 bytes, `up` and `hit` are two 16 bits floats in `fall`.

The other measures of this page are from before these fixes.

## What to do

**Go to the GPU for the million.** There is 4 times the room needed, the results are as good, and the display finds its data there.

1. ~~Fix the walkers that stop outside of the field.~~ Done.
2. Keep the ECS of the CPU: it is the reference of the tests, and enough for the machines without a good GPU. The AMD card does 100 ticks per second
   up to about 130,000 walkers.
3. Done: the walkers are in the engine behind the functions of `ECS.hpp`, with 8 pushes and the bullets in order.
4. Draw from `Poses`, with the frustum on the GPU and simple models far away. This is where the time will go.
5. Then the flow field: on another thread, or on the GPU, to cover the whole crowd.

Not done: drawing, the flow field on the GPU, a field bigger than 128 blocks, bullet and bomb poses, a chunk table that moves,
more than 1,000,000 walkers, a native Linux or Windows driver.

## The start

The driver (Mesa on Direct3D 12) only finishes a shader when it is used: 5 to 70 ms for each, 500 ms for all of them. The game stopped for
that time in the first tick, and again at the first spit. Now `finish_shaders` uses each one when it is loaded, for nobody: the number of
groups is in a buffer (`glDispatchComputeIndirect`), so the driver does not know that it is 0 and finishes the shader.

| | first tick, everything on | worst tick, a million |
|---|---|---|
| before | 505 ms | 15.7 ms (the first bullet) |
| now | 15 ms | 3.3 ms |

The loading is as much longer. The first two frames of the window are still 0.2 s each, for the shaders that draw: nothing is on the
screen before them. A new program must be in the list of `load_shaders`, `gpu_nothing_is_slow_the_first_time` checks it.

## Limits that are known

Around a player who does not move, once the crowd has settled, 8 passes do **not** give the crowd of the CPU: it is less squeezed
(overlap 0.159, 0.228 on the CPU) and 17% wider. 4 passes give the same width. Measured by `make test-gpu`, see [gpu-tests.md](gpu-tests.md).

`make test-gpu` compares the crowd with the ECS of the CPU. No `KNOWN_BUG` is left:

- **Bullets**: 16,384 fly at once (it was 1,024), the oldest ones are lost after that. Their places are used in turn, and only the part with
  bullets is looked at. All of them look for who is on their way at the same time, and the ones that meet nobody also fly there.
  Only the ones that touch somebody go one after the other, because the first may kill who the second would hit.
- **The free slots** go in their queue from the smallest (`free_slots.glsl`: one bit for each dead, then the bits are counted), and not in the
  order in which the card finished them. So two runs are the same to the last bit, even when only a part of the dead come back.

Over 512 deaths or 128 impacts in a tick, all are counted but only that many are given to the game, so the others leave no body
and no dust. Health and damage stop at about a million (`HP_MOST`), so that two of them are still an int.

A clear is done before everything else of its tick (`clear.glsl`): who is sent after it, even in the same tick, stays.

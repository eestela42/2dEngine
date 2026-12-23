# A million monsters

The goal: 1,000,000 walkers, more than 100 complete ticks per second (10 ms each), no feature removed.
Headless first, then with the display. More features are added as stress tests once it holds.

## How it is measured

`make bench-stress` (`bench/stress_bench.cpp`): everything at once. The player runs, a gun shoots 8 bullets per tick,
a bomb digs the walls every 5 ticks, who dies comes back. 0.7 walker per block, 5% of stones.
"OK" means that 95% of the ticks take less than 10 ms.
"places" is a hash of where everybody ended: it must not depend on the number of threads.

The game itself still ticks 20 times per second (`ECS_TICK_RATE`): the 100 is what the ECS is able to do.

## Before any optimization

Ryzen 7 7700X, one thread, in microseconds per tick:

| walkers | tick | push | bullet | chase | move | the rest |
|---|---|---|---|---|---|---|
| 4,096 | 3,092 | 1,396 | 1,090 | 164 | 103 | 339 |
| 16,384 | 13,647 | 6,822 | 4,714 | 677 | 410 | 1,024 |
| 65,536 | 105,763 | 77,654 | 19,221 | 3,395 | 1,936 | 3,557 |
| 262,144 | 910,832 | 811,789 | 72,165 | 10,051 | 6,497 | 10,330 |
| 1,000,000 | stopped after 10 minutes | | | | | |

- **push**: the grid has 128 x 128 cells and wraps around. On a big land, walkers far from each other share a cell.
- **bullet**: each bullet looks at every walker.

## Now

16 threads, "everything at once", in microseconds per tick:

| what changed | 4,096 | 65,536 | 262,144 | 1,000,000 | ticks/s with a million |
|---|---|---|---|---|---|
| before | 3,092 | 105,763 | 910,832 | too long | |
| crowd sorted by block, threads ([crowd.md](crowd.md)) | 1,047 | 5,474 | 13,923 | 42,949 | 23 |
| pairs listed once, tiles read chunk by chunk, `unstick` only for the new ones | 926 | 5,142 | 12,955 | 37,663 to 40,158 | 25 to 27 |

The crowd is as good as before: with 65,536 walkers, the mean overlap is 0.0188 block (it was 0.0191), nobody in a wall.

With a million: push 23,002, snapshot 4,752, chase 3,214, move 2,665, the rest 4,030.

### What limits it

- **The memory.** The first step of the sort and the snapshot take the same time with 8 and with 16 threads:
  they wait for the memory. Only fewer bytes per walker can make them faster.
- **The pushes.** 4 passes of 3 ms. About half of it is for the bodies next to a stone.

### Tried, and not kept

- `-O3 -march=native`: 4% faster.
- the 3x3 blocks around each body kept in 9 bits, to never read the tiles during the pushes: same result, same time.
  What costs is to compute the collision, not to read the tiles.
- huge memory pages (`GLIBC_TUNABLES=glibc.malloc.hugetlb=1`): 38.4 ms to 37.1 ms, no more than the noise.
- the walkers created in the order of their blocks, so all their components are close in memory: 38.4 ms to 34.1 ms.
  To keep them in this order, their ids would have to change during the game. Too much for 10%.

### Can the CPU do it ?

No: about 33 ms now, and no part of the tick is slow alone any more. Without the push, all the rest still takes 14 ms.

### The GPU can

The same war in compute shaders ([gpu.md](gpu.md)), with a million walkers, on an RTX 4070 SUPER:
**2.4 ms per tick, 412 ticks per second**, through `ecs_tick` as the game does it. Nobody in a wall, and the overlaps are like the CPU's.
So the simulation goes to the GPU. The ECS of the CPU stays: it is what the GPU is compared with in the tests,
and it is for the computers without a good GPU (on the integrated GPU of the Ryzen, the GPU version only does 16 ticks/s).

### In the real window

RTX 4070 SUPER, 1440x900, no vsync, a million walkers alive, the second half of a 20 s run:

| camera | frame | drawn |
|---|---|---|
| of the game (the crowd has not arrived yet) | 7.9 ms, 95% 12.1 | 0 |
| 250 blocks away, almost no fog, 43 chunks around | 30 ms, 95% 33 | 173,000 walkers, 1,194 chunks |
| the same without any walker | 39 ms, 95% 54 | 1,194 chunks |
| the same as the second one, 16 chunks around | 12 ms, 95% 14 | 151,000 walkers, 620 chunks |

- **The walkers are not what is slow: the chunks are.** Each one is a draw call, for the camera then for the 4 shadow maps.
- A tick takes 8 ms of the GPU here and 2.6 ms in the benchmark: the card is at 38% and lowers its clocks (450 to 810 MHz
  instead of 2,800). It is still under 10 ms.

To do it again, in a parameters file: `entities.count = 1000000`, `entities.radius = 675`, `world.render_distance = 43`,
`run.vsync = 0`, `run.seconds = 20`, `run.picture = image.ppm`.
WSL takes the AMD card by default: `MESA_D3D12_DEFAULT_ADAPTER_NAME=NVIDIA ./ft_miencraft --params file.conf`.

### A bug that made the measures wrong

Further than the flow field, a walker that touched a stone stayed there for ever. With a million, nearly all of them are
that far, so they made a crowd that did not walk. It is fixed: the measures above are from before,
33,152 us per tick for a million is from after.

## The branches

| branch | what |
|---|---|
| `ai/21-stress-monsters` | the benchmark, this plan |
| `ai/22-ecs-parallel` | data oriented CPU: grid sorted by cell, threads, smaller data |
| `ai/23-stress-tests` | independent tests: what must stay true whatever the optimization |
| `ai/24-gpu-probe` | what the GPU can do: the same crowd in compute shaders, measured |
| `ai/25-draw-million` | to draw them: levels of detail, culling |
| `ai/26-gpu-crowd` | 22, 23 and 24 together, then the GPU crowd inside of the game |

If the CPU cannot do it, the simulation goes to the GPU, and the display reads it there without a copy.

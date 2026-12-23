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

The crowd is as good as before: with 65,536 walkers, the mean overlap is 0.0188 block (it was 0.0191), nobody in a wall.

With a million: push 27,489, snapshot 4,732, chase 2,992, move 2,464, unstick 1,511, the rest 3,761.

## The branches

| branch | what |
|---|---|
| `ai/21-stress-monsters` | the benchmark, this plan |
| `ai/22-ecs-parallel` | data oriented CPU: grid sorted by cell, threads, smaller data |
| `ai/23-stress-tests` | independent tests: what must stay true whatever the optimization |
| `ai/24-gpu-probe` | what the GPU can do: the same crowd in compute shaders, measured |

If the CPU cannot do it, the simulation goes to the GPU, and the display reads it there without a copy.

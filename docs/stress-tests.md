# The stress tests

They say what must stay true when the ECS is optimized (threads, sorted grid, other data, GPU: [million.md](million.md)).
They only use the functions of `ECS.hpp` and read the component arrays. What had to happen is computed by the test,
by looking at everybody: never with the grid, `tiles_ray` or `blast_power`.

```
make test                  everything, then test-many
make test T=stress         only these, about 5 seconds
make test-many             only the ones with 20,000 walkers
make test SAN=address T=stress
setarch -R make test SAN=thread T=stress       setarch: the sanitizer does not start with the random addresses of WSL
```

`test-many` is another program (`run_tests-many`), built with `ECS_MAX_ENTITIES=32768`: the game keeps its 4096.
There, `STRESS_MANY` is 1 and only the `stress_many_` tests exist.

## What each group guards

| file | tests | what must stay true |
|---|---|---|
| `test_stress.cpp` | `crowd`, `far` | they do not overlap much, in the negatives and between chunks too. Who is alone does not move by one bit, even with somebody 32, 64... 4096 blocks away |
| | `player` | no walker in the player, even when they run in the crowd |
| | `wall`, `unloaded`, `stones` | never in a block, never through a wall of one block (diagonal too) even thrown by a bomb, never in a chunk that is not loaded |
| | `door`, `line` | everybody goes to the player: a door of one block is never locked, and both ways to chase work |
| `test_stress_fire.cpp` | `bullets` | the first one on the way is hit, once, and nobody else. Never behind a wall or after the range. The dead stop nothing. Each bullet has its own luck |
| | `bombs` | exactly who is in the blast is hurt, as much as it should, and thrown the right way. Exactly these blocks are dug. Chains, one event each |
| `test_stress_life.cpp` | `war_counts`, `slots`, `new`, `orders` | came - died = alive at each tick. No slot lost or given twice, nothing left of the old one. 64 orders per tick, all done |
| | `snapshots` | prev is the curr of the tick before, for each entity. Whole and still when another thread reads it |
| | `animation`, `turn`, `flash`, `drawn` | legs follow the speed, turns by the short side, red only when hurt |
| | `same_war_twice` | the same run gives the same bits |

The order of the entities in a snapshot is free, and so is the order of the systems.

## The thresholds

A squeezed crowd always overlaps a bit, so these are measured, not exact.

| what | measured | limit | when it is broken |
|---|---|---|---|
| overlap, mean of the worst neighbour of each one (blocks) | 0.09 to 0.126 (30 crowds) | 0.16 | 0.24 to 0.28 with 1 pass of push |
| pairs that overlap by more than a third, for 1200 walkers | 41 to 109 | 180 | 645 to 884 with 1 pass |
| worst overlap (0.7: exactly on somebody) | 0.42 to 0.65 | 0.69 | not a good sign alone |
| mean distance to the player after 10 s | 7.96 to 8.74 | 7.4 to 9.5 | 6.4 to 7.3 with 1 pass: too squeezed |
| in the player | 0.000 | 0.05 | |
| 40 walkers and a door of one block, 30 s | 33 to 40 pass | more than 26 | 0 to 22 without `squeeze` |
| 200 walkers and the door on the side, 40 s | 62 to 71 pass | more than 45 | |
| pierce odds, 3000 bullets | within 1% | 4% (4 times the deviation) | |

If a better engine is out of a limit because it is better (a faster door), change the limit here and in the test.

## Do they fail when they should ?

The engine was broken in 41 ways, one at a time: 40 are caught (half of the neighbours, a push pass less, walls ignored,
second target hit, slot not freed or freed twice, prev of two ticks ago, a random number from the clock...).
The one that is not caught changes no result: without the check of the cell in `push_neighbours`, far walkers are compared
for nothing, and the distance says no. It is only slower.
Bullets: the shots that pass at less than 0.002 block of an edge are thrown again, two right engines could disagree.

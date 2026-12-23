# How the monsters find the player: straight, or a flow field?

Question: is it better to store on each block the direction to the player, to have many more monsters?

**Short answer**

- **It is better, but not because it is faster.** The monsters go around the walls: with the flow field they all arrive,
  if they start inside of its radius. Without it, many stay stuck behind stones.
- **It does not allow more monsters.** Going straight was already nearly free. What limits their number is `push`
  (they do not walk through each other): about 90% of the time with 65,536 monsters.
- It costs about 0.5 ms for each block the player crosses, out of the 50 ms of a tick, for 10 monsters as for 65,536.

So the flow field is the default. The other way is still there.

## The two ways

| `walkers.chase` | name | how |
|---|---|---|
| 0 | straight (`CHASE_LINE`) | walks to the player. Blocked: goes on the side for 0.4 s, then straight again |
| 1 | flow field (`CHASE_FLOW`) | reads the arrow of its block. Straight where there is no arrow |

To swap: `walkers.chase` in the params file, the *Entities* menu while the game runs, or `ecs_send_chase`.
To add a third one: a name in `e_chase`, a function, its line in `g_chases` (`Systems.cpp`).

### How the flow field works (`Flow.hpp/.cpp`)

1. Start from the block of the player, and go outside, always the closest block first (Dijkstra). A step costs 5, a
   diagonal one 7. Never through the corner between two blocks.
2. Each block keeps its cost, and an arrow to the block it was reached from: the next one on the shortest way.
3. A monster reads the arrow under its feet. That is all it has to do, whatever the map.

It is made again only when the player changes block, or when the world changes (a chunk, a bomb).
It covers `walkers.flow_radius` blocks around the player (128, 256 at most).

Two problems found on the way, and their solutions:

- **Only 8 directions.** Far monsters would walk in lines like a star. So a monster goes straight to the player each time
  the next block on this line is also closer to them. On an open field, it is exactly a straight line (tested).
- **Locked doors.** In front of a door of one block, two monsters side by side, pushed by the others, locked it:
  on 3 random maps of 12, 10 to 15 monsters of 150 were still there after 3 minutes, even when the stuck ones stepped
  back from time to time. Now a monster stuck against a wall gets thinner for the
  others (never for the walls) until it moves again. All of them arrive, on the 12 maps.

## The method

`make bench-chase` (`bench/chase_bench.cpp`, about 40 s). The ECS alone, without the game or the graphics, compiled with
room for 65,536 monsters (4,096 in the game). Same seed, same maps, same start for both ways.

The lands are 544x544 blocks, what the game loads by default:

| land | what it tests |
|---|---|
| open | no wall: the flow field is useless, what does it cost? |
| stones 5% | the game |
| stones 20%, 35% | more and more closed |
| rooms | 16x16 rooms, one door of 2 blocks in each wall |
| cups | traps that open away from the player: the way is to go back |
| maze | corridors of 3 blocks |

Two things are measured:

- **time**: each system of a tick, alone. Mean of 60 ticks (20 for 65,536 monsters). The player runs in a circle at
  8 blocks per second, so the field is made again about every 2 ticks: the mean below is about half of a full one.
- **who arrives**: monsters start only where a way exists. They have 3 times the time that the slowest one needs.
  The number in brackets is their time compared with the shortest way.

Machine: Ryzen 7 7700X, WSL, `-O2`, one thread. A tick has 50 ms.

## The results

### Who arrives (300 monsters)

| land | from (blocks) | straight | flow, radius 128 | flow, radius 256 |
|---|---|---|---|---|
| open | 25-35 | 100% (0.9) | 100% (0.9) | 100% (0.9) |
| open | 220-250 | 100% (1.0) | 100% (1.0) | 100% (1.0) |
| **stones 5%** (the game) | 25-35 | 96% (1.2) | 100% (1.1) | 100% (1.1) |
| **stones 5%** | 90-110 | 89% (1.1) | 100% (1.0) | 100% (1.0) |
| **stones 5%** | 220-250 | 80% (1.1) | 80% (1.8) | 100% (1.0) |
| stones 20% | 25-35 | 58% (2.1) | 100% (1.4) | 100% (1.4) |
| stones 20% | 90-110 | 16% (1.9) | 100% (1.2) | 100% (1.2) |
| stones 20% | 220-250 | 5% (1.8) | 2% (1.8) | 100% (1.1) |
| stones 35% | 90-110 | 0% | 100% (1.3) | 100% (1.3) |
| rooms | 25-35 | 36% (1.6) | 100% (1.4) | 100% (1.4) |
| rooms | 90-110 | 1% (1.3) | 100% (1.2) | 100% (1.2) |
| rooms | 220-250 | 0% | 25% (2.6) | 100% (1.1) |
| cups | 90-110 | 15% (1.0) | 100% (1.1) | 100% (1.1) |
| maze | 90-110 | 9% (1.1) | 100% (1.2) | 100% (1.2) |

- Inside of its radius, the flow field brings 100% of them, on all the lands.
- **Outside of its radius it is as bad as straight**, because it is straight. If monsters start far, use 256.
- 0.9 is not faster than possible: the field counts in 8 directions, so its lengths are up to 8% too long.

More or fewer monsters, from 60-110 blocks:

| land | monsters | straight | flow, radius 128 |
|---|---|---|---|
| stones 5% | 100 | 77% (1.2) | 100% (1.0) |
| stones 5% | 1000 | 93% (1.1) | 100% (1.0) |
| stones 5% | 4096 | 96% (1.2) | 100% (1.1) |
| rooms | 100 | 2% (1.1) | 100% (1.1) |
| rooms | 1000 | 18% (1.6) | 100% (1.2) |
| rooms | 4096 | 34% (1.5) | 100% (1.7) |

A crowd helps the straight way: the others push the stuck ones out. With the flow field, the doors are too small for
4,096 monsters, so they wait (1.7).

### The time of a tick (µs), stones 5%, on 250 blocks, radius 128

| monsters | | field | chase | push | others | total | of 50 ms |
|---|---|---|---|---|---|---|---|
| 100 | straight | 0 | 2 | 2 | 5 | 9 | 0.0% |
| 100 | flow | 516 | 4 | 2 | 5 | 527 | 1.1% |
| 1,000 | straight | 0 | 19 | 47 | 48 | 114 | 0.2% |
| 1,000 | flow | 517 | 36 | 52 | 50 | 655 | 1.3% |
| 4,096 | straight | 0 | 102 | 332 | 198 | 632 | 1.3% |
| 4,096 | flow | 537 | 153 | 378 | 208 | 1,277 | 2.6% |
| 16,384 | straight | 0 | 407 | 3,911 | 847 | 5,165 | 10% |
| 16,384 | flow | 494 | 654 | 3,897 | 763 | 5,808 | 12% |
| 65,536 | straight | 0 | 1,629 | 44,232 | 3,389 | 49,250 | 98% |
| 65,536 | flow | 534 | 2,559 | 46,730 | 3,120 | 52,944 | 106% |

- The field costs the same for 10 or 65,536 monsters. That is its strength against a way computed for each monster (A*),
  which was not measured here.
- Reading the arrow is not cheaper than going straight: about 40 ns for each monster, against 25.
- **`push` is the limit.** 4 times more monsters on the same land cost it 10 times more.

How close they are matters more than the way they chase (4,096 monsters, total in µs):

| spread on | straight | flow |
|---|---|---|
| 30 blocks | 2,941 | 3,499 |
| 60 | 1,106 | 1,566 |
| 120 | 706 | 1,238 |
| 250 | 618 | 1,188 |

### Making the field once (µs)

| land | radius 32 | 64 | 128 | 256 |
|---|---|---|---|---|
| open | 44 | 138 | 582 | 2,285 |
| stones 5% | 57 | 316 | 1,033 | 4,141 |
| stones 20% | 67 | 288 | 1,153 | 4,730 |
| rooms | 56 | 227 | 861 | 3,412 |
| maze | 44 | 181 | 779 | 3,155 |

Twice the radius: about 4 times the time. The worst case, the world changing at every tick (1,000 monsters, stones 5%):

| | mean tick | worst tick |
|---|---|---|
| straight | 349 | 475 |
| flow 64 | 656 | 809 |
| flow 128 | 1,446 | 1,697 |
| flow 256 | 4,788 | 5,387 |

The player who does not move costs nothing: the field is not made again.

## Conclusions

| situation | the best | why |
|---|---|---|
| the game today (100 monsters at 60 blocks, stones 5%) | flow, 128 | nobody stays stuck, for 1% of a tick |
| walls, rooms, mazes | flow | straight does not work |
| monsters further than 128 blocks | flow, 256 | everybody arrives, for 4 to 10% of a tick in the worst case |
| monsters always close | flow, 64 | the same, about 4 times cheaper |
| no wall at all | straight | the same result, for free |
| very few monsters, and every µs counts | straight | the field costs the same for one monster |
| many more monsters | either one | make `push` faster first |

To really have many more monsters, in this order:

1. raise `ECS_MAX_ENTITIES` (4,096 now). The ECS has room for about 16,000 in 12% of a tick;
2. check the graphics: each monster is about 1,400 triangles, and nothing here measures it;
3. make `push` faster (several threads, or fewer passes for the far ones).

## How it was checked

- The costs are the same as those of a much simpler and slower program, on every block, for 15 random maps
  (`flow_finds_the_shortest_ways`).
- Every arrow of a random map goes to a closer block, never through a wall or a corner.
- 150 monsters on 12 maps with 30% of stones: all arrive, and none is ever inside of a wall.
- `make bench` (the real world): the six "places" numbers of the straight way are the same as before this work, so the
  comparison is with the real old way.
- The benchmark was run twice: who arrives is identical, and the conclusions do not change with the times. A time can
  move by about 10%, and more for the very small ones or with 65,536 monsters.
- With 10 times the time instead of 3 (`./run_bench_chase 10`), the straight way brings at most 3% more: they are stuck,
  not slow.

## What this does not say

- The maps are made for the test. Only "stones 5%" looks like the game.
- The time of the graphics is not measured.
- The monsters all want the same player. With several players, one field for each is needed.

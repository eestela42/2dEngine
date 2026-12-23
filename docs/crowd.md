# The crowd: many bodies that push each other

Code: `Crowd.hpp/.cpp`, `Workers.hpp/.cpp` in `classes/ECS`. The goal and the measures: [million.md](million.md).

## Sorted by block

To find who touches who, each body only looks at the blocks around it. Before, each block had a linked list of ids:
to read a neighbour was to jump anywhere in memory. Now the bodies are **copied in the order of their blocks**:

```
blocks of a row      | 0 | 1   | 2 | 3 |
start                  0   1     3   3   4
pos                  [ a | b c |   | d ]        who is on block 1: from start[1] to start[2]
```

A body and its neighbours are side by side. `crowd_sort` makes it at each tick, `crowd_push` works on the copy,
then `write_back` gives the places and the speeds to the entities.

What is read for every pair (`pos`, `room`) is alone in its arrays. The rest (`body`) is only read when two bodies touch.

**Each pair once.** A block looks at itself and at 4 of its neighbours. The 4 others will look at it.
In memory it is two ranges, without any test:

```
row x       .  [ me | y+1 ]          from me to the end of y+1
row x + 1   [ y-1 |  y  | y+1 ]
```

The grid wraps around, and its side follows the number of entities. Two blocks far away can share a slot:
it is still right, since the distance is what decides.

**The pairs once per tick.** `find_pairs` lists who is close to who, then the 4 passes read this list.
It has no branch: who is close is random for the CPU, and to guess wrong costs more than to write one pair for nothing.

**The walls.** A body with nothing solid around its block, that stays on its block, cannot touch a wall.
`BODY_NEAR_WALL` says it once per tick, so most pushes do not look at the tiles.

## Several threads, always the same result

The rule: **the number of threads changes nothing but the time**. `make test T=crowd` checks it, bit by bit.

The grid is cut in stripes of 16 rows. A stripe writes on its rows, and on the first row of the next one.
So all the even stripes work at the same time, then all the odd ones: nobody writes where another one reads.

```
stripe 0   ====  first
stripe 1   ----         then
stripe 2   ====  first
stripe 3   ----         then
```

The sort is in two steps, by stripe then by block, and keeps the order of the ids: it is the same each time too.

## Use the threads in a system

When an entity only writes its own components:

```cpp
ecs_each_parallel(ecs, COMP_ROTATION, [=](int id) { ecs->rotation[id].yaw += 1; });
```

- no `ecs_random` there (its order would depend on the threads): `ecs_random_of(ecs, id, salt, min, max)`
- no `ecs_spawn`, no `ecs_kill` of somebody else, no counter: use `ECS_EACH` for these
- to read the tiles is fine, `tiles_refresh` and digging are not

Few entities: everything stays on one thread, to wake the others would be longer.

ThreadSanitizer needs this on WSL: `make run_tests-thread SAN=thread && setarch -R ./run_tests-thread crowd`

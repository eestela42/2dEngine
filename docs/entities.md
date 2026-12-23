# Entities (ECS)

Code: `includes/classes/ECS/ECS.hpp`, `srcs/classes/ECS/`.

An entity is a number. Its components are in arrays, at this number. A system is a function that goes
through the entities that have some components. The systems run 20 times per second, in the order of
`g_systems` (`Systems.cpp`):

| system | does |
|---|---|
| unstick | takes out the entities that are inside a wall |
| flow | the arrows to the player on each block, when they changed ([pathfinding.md](pathfinding.md)) |
| chase | walkers go to the player, with the arrows or straight (`walkers.chase`) |
| move | speed, and collisions with the blocks |
| push | the entities do not walk through each other |
| bomb | the fuse, then the explosion: digs, hurts, pushes, lights the other bombs |
| bullet | goes forward until it hits something |
| rotate, animate | what we see: direction, legs |
| health | dead: it leaves the ECS, its body becomes a ragdoll |

## Bombs

Put under the player by `ecs_send_bomb`. A bomb has no velocity and no collider, so nothing can move it.

The explosion has two shapes together (`Blast.hpp`): a disc, and a cross like in Bomberman.

```
bomb.radius       = 3.5     the disc
bomb.cross_length = 8       each arm, in blocks from the bomb. 0: no cross
bomb.cross_width  = 3       of the arms: 1, 3, 5...
```

The blocks do not stop the arms: they are dug. `blast_power` says how strong it is at a place, and everything uses it:
walkers, other bombs, bodies on the ground.

**An upgrade of the bomb:** each bomb has its own `t_blast`, copied from the settings in `ecs_spawn_bomb`. Change it there.

## The dead: ragdolls

Code: `Ragdoll.hpp/.cpp`. A dead walker is not an entity any more. The ECS only writes a `t_death` in the snapshot: where,
in which pose, how fast it is thrown. The main thread makes a body from it, which starts in the same pose.

A body is 13 points (head, shoulders, elbows...) that fall freely, and links that keep their distances. The knees and
the elbows bend on one side only. It lies on the ground and on the blocks, and the bombs throw it again.
A body that does not move any more costs nothing.

- how many, how long: `ragdolls.max`, `ragdolls.seconds`
- how different two deaths are: `ragdolls.random` (0: always the same, 1: normal, 2: wild). What changes is in `random_chance`
- heavier, more slippery, stiffer: the numbers at the top of `Ragdoll.cpp`
- how far a bullet or a bomb throws it: `hit_target` and `explode` (`Systems.cpp`)
- its shape: `g_body` (the points) and `g_links`. The parts of the model say which bone they follow (`EntityModels.cpp`)

The bodies go through each other and through the player.

## Bullets

A bullet crosses several blocks in one tick, so its whole way is checked, not only where it ends:
`tiles_ray` finds the first wall, then `crowd_first_on_line` ([crowd.md](crowd.md)) finds the entities before it, one after the other.
A bullet hurts each entity once, and has a chance to go through it. A wall always stops it.
It remembers the `birth` of who it hit, not the id: an id is used again after a death.

How many it goes through is random, set with 3 numbers (`Pierce.hpp`): `{5, 7, 50}` = 50% of the bullets go through 5 to 7.
The others stop before for one half, after for the other half. `pierce_odds` finds the chance at each enemy from them:
it gets smaller each time, so a bullet always stops in the end.

A bullet that stopped stays one more tick, so it is drawn up to the point where it hit.

## From the ECS to the screen

At the end of a tick, `write_snapshot` copies what is needed to draw. The game is faster than 20 frames per
second, so each entity is drawn between its last two ticks, by the GPU: [draw-crowd.md](draw-crowd.md).

What happens once (an explosion, a death, a bullet on a wall) would be missed if a snapshot is not read. So these
events are numbered, the last ones stay in the snapshot, and the reader remembers the last number it saw
(`gas_follow_ecs`, `ragdolls_follow_ecs`).

## Add something

- **a component**: a `COMP_` bit, a struct, an array in `t_ecs`, its reset in `ecs_spawn`
- **a system**: a function, and its line in `g_systems`
- **an entity**: an `ecs_spawn_...` function, a `MODEL_`, its parts in `entity_model` (`EntityModels.cpp`)
- **an order from the main thread**: a `CMD_`, an `ecs_send_...` function, its case in `run_command`

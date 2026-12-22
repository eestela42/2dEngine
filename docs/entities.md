# Entities (ECS)

Code: `includes/classes/ECS/ECS.hpp`, `srcs/classes/ECS/`.

An entity is a number. Its components are in arrays, at this number. A system is a function that goes
through the entities that have some components. The systems run 20 times per second, in the order of
`g_systems` (`Systems.cpp`):

| system | does |
|---|---|
| unstick | takes out the entities that are inside a wall |
| chase | walkers go to the player, and around what blocks them |
| move | speed, and collisions with the blocks |
| push | the entities do not walk through each other |
| bomb | the fuse, then the explosion: digs, hurts, pushes, lights the other bombs |
| bullet | goes forward until it hits something |
| rotate, animate | what we see: direction, legs |
| health | dead: it falls and vanishes |
| lifetime | removes what is finished |

## Bombs

Put under the player by `ecs_send_bomb`. A bomb has no velocity and no collider, so nothing can move it.

## Bullets

A bullet crosses several blocks in one tick, so its whole way is checked, not only where it ends:
`tiles_ray` finds the first wall, then `first_target` finds the entities before it, one after the other.
A bullet hurts each entity once, and has a chance to go through it. A wall always stops it.

How many it goes through is random, set with 3 numbers (`Pierce.hpp`): `{5, 7, 50}` = 50% of the bullets go through 5 to 7.
The others stop before for one half, after for the other half. `pierce_odds` finds the chance at each enemy from them:
it gets smaller each time, so a bullet always stops in the end.

A bullet that stopped stays one more tick, so it is drawn up to the point where it hit.

## From the ECS to the screen

At the end of a tick, `write_snapshot` copies what is needed to draw. The game is faster than 20 frames per
second, so `EntityRenderer` draws each entity between its last two ticks.

What happens once (an explosion, a bullet on a wall) would be missed if a snapshot is not read. So these
events are numbered, the last ones stay in the snapshot, and the reader remembers the last number it saw
(`gas_follow_ecs`).

## Add something

- **a component**: a `COMP_` bit, a struct, an array in `t_ecs`, its reset in `ecs_spawn`
- **a system**: a function, and its line in `g_systems`
- **an entity**: an `ecs_spawn_...` function, a `MODEL_`, its parts in `entity_model` (`EntityModels.cpp`)
- **an order from the main thread**: a `CMD_`, an `ecs_send_...` function, its case in `run_command`

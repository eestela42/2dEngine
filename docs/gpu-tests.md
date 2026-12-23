# The tests of the crowd on the GPU

They run the crowd of [gpu.md](gpu.md) without a window, and compare it with the ECS of the CPU, or with simple loops
that share no code with the shaders. About one minute.

```
make test-gpu                  every test, on the NVIDIA card
make test-gpu T=clear          only the tests whose name contains "clear"
make test-gpu GPU=AMD          on another card
./run_tests_gpu -v door        show the logs too (TEST_GPU=AMD to choose the card)
```

No such card: it says so, nothing is tested and nothing fails. `make test` does not build these tests.
They are another program because they need OpenGL, and an ECS with room for a million entities.

## The known bugs

A `KNOWN_BUG(name, "what is wrong")` is a test that fails for a reason that is known. It is written `BUG`, and said again at the end.
It does not make the run fail. When the bug is fixed the test passes, and **then** the run fails:
change `KNOWN_BUG` to `TEST`, and it guards the fix.

2 of the 18 that were found are left: see the limits in [gpu.md](gpu.md).

## What each file guards

| file | what must stay true |
|---|---|
| `test_gpu_life.cpp` | who is sent is there, once, in its disc, even with 40 orders in a tick. Full: the others are lost and nobody is replaced. 300 slots used again for 400 ticks: `gpu_crowd_alive` and `death_count` are right at each tick, `delay` ticks late. A clear takes everybody and all the bullets, without a death. No GPU, or freed: the ECS goes on |
| `test_gpu_fight.cpp` | the same bullets, bombs and blows hurt the same walkers as on the CPU. Each death is given once, with the right place and size |
| `test_gpu_crowd.cpp` | bullets in all directions find every stone where it is, when the player walks, jumps, and when chunks change, leave and come back. Each walker walks as the one of the CPU. Nobody in a wall. The crowd is not too squeezed. The same run gives the same bytes |

`gpu.hpp` has what they share. A `t_scene` is a land, its ECS and its crowd: it is freed at the end of the test,
and an OpenGL error makes the test fail.

## How the comparisons work

- **The slot i is the walker i of the ECS** when `gpu_crowd_create` takes them, as long as nobody new comes.
- **Walkers that do not walk and do not touch**: then nothing is luck, and health, places and speeds must be the same.
- **Walking without the pushes** (`push_passes = 0`, and no `COMP_PUSH` on the CPU): the same places after 120 ticks.
  Only a walker blocked on both axes chooses at random. They are 2 to 3%, they are not compared, and *all* the others are at the same place.
- **With the pushes** nobody is at the same place: only the means are compared.

| what | measured | limit |
|---|---|---|
| overlap with the worst neighbour, 1500 walkers of all kinds around the player, 15 s | CPU 0.228, GPU 0.159 | less than 95% of the CPU |
| their mean distance to the player | CPU 6.58, GPU 7.72 | 1.00 to 1.24 times the CPU |
| 60 walkers and a door of one block, 40 s | 60 pass | more than 40 |
| part of the bullets that hits each walker of a line, 4000 bullets | within 0.007 | 0.04 |

So around the player, the 8 passes of the GPU make a crowd that is less squeezed and wider than on the CPU. With 4 passes it is as wide
(6.65), with a bit more overlap (0.250).

## Do they fail when they should ?

The shaders or `GpuCrowd.cpp` were broken in 30 ways, one at a time: the run was wrong each time. 29 by a test that fails
(a batch lost, one walker too many, events read one tick early, a chunk not sent, the flow field of the old radius, a brute as light as
the others, 3 passes of push, walls ignored by the pushes, a bullet that hits twice, a sum that depends on the order in a cell...),
and one by a crash: when the driver stays in the ECS after `gpu_crowd_free`, the program stops there.

5 of the first known bugs were also fixed for a moment (the bullets after a big push, the ones straight to +y, the squeeze, the counts of
deaths and impacts, the bombs after a clear): each time only the test of this bug said it is gone, and nothing else changed.

`gpu_shaders_of_the_display` loads the shaders of the display as the game does: one that is broken stops the tests, and the log says why.

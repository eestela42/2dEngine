# Tests

```
make test                  build and run every test
make test T=entities       only the tests whose name contains "entities"
./run_tests -v chase       show the logs too (what the test and the engine printed)
./run_tests --list         the names of the tests
make test SAN=address      with AddressSanitizer
make test-many             the stress tests with 20,000 walkers (make test runs them too)
```

The tests have no window and no graphics: they are built on the headless objects.
The result is printed, and written in `headless/tests/report.log` (ignored by git).

## How a test is made

A test sets the starting conditions, does something, then checks what happened:

```cpp
#include "framework/test.hpp"

TEST(entities_chase_the_player)
{
	// conditions: tests/params/base.conf, then open_field.conf, then this line
	Simulation sim(test_params("open_field.conf", "entity = 20 0"));
	REQUIRE(sim.waitForChunks());          // the world around the player is ready

	sim.frames(60);                        // one second of game: 20 ECS cycles

	const glm::vec2 entity = sim.entityPositions()[0];
	CHECK_NEAR(entity.x, 10, 0.01);        // 20 cycles of 0.5 block
}
```

Put it in any `.cpp` of `tests/`, it is found and run, nothing to register.
A new file is built by `make test` too.

## The conditions: `test_params(file, extra)`

Every test starts from the defaults of the code (the settings structs grouped in `includes/classes/Params.hpp`), then:

1. `tests/params/base.conf`: common to every test (small world, seed 42, 5% of stone, nobody)
2. `tests/params/<file>`: a named situation, like `open_field.conf` (no stone) or `crowd.conf`
3. `extra`: lines for this test only, like `"entity = 20 0\nplayer.speed = 0.5"`

All the parameters are listed in `params.example.conf`.
A situation used by several tests deserves its own file in `tests/params/`.

## What a Simulation can do

See `includes/classes/Game/Simulation.hpp`. In short:

| act                                   | look                          |
|---------------------------------------|-------------------------------|
| `frames(n)`, `frame(input)`           | `playerPosition()`            |
| `walk(Simulation::RIGHT, n, sprint)`  | `entityPositions()` (walkers) |
| `teleportPlayer({x, z})`              | `entityCount(MODEL_BOMB)`     |
| `explode()`, `placeBomb()`            | `isBlock(x, z)`               |
| `shootAt({x, z}, n)`, `reload()`, `nextGun()` | `player().GetGuns()`  |
| `setBlock(x, z, STONE)`               | `loadedChunks()`, `seed()`    |
| `ecsTicks(n)`                         | `chunks()`, `player()`, `ecs()` |

Positions are `x z` on the ground. With the default camera, `FORWARD` is -z and `RIGHT` is +x.
A frame is one input to the player; the ECS ticks every `run.fps / ECS_TICK_RATE` frames (3).
`frame()` waits for the chunks when the player enters a new chunk, so the result never depends
on the speed of the chunk thread.

## Two kinds of tests

- `test_ecs.cpp`: the ECS alone, on a small map made by the test (`t_map`), ticked by hand.
  Fast and exact: for the rules of one system.
- the others: a `Simulation`, the real chunks + player + ECS, set up from parameters.
  For what the game does when things play together.

`test_stress*.cpp` are of the first kind, with thousands of walkers: [docs/stress-tests.md](../docs/stress-tests.md).

## The checks

| macro                          | when it fails                                       |
|--------------------------------|-----------------------------------------------------|
| `CHECK(condition)`             | written down, the test goes on                      |
| `CHECK_EQ(a, b)`, `_NE _LT _LE _GT _GE` | same, and both values are printed          |
| `CHECK_NEAR(value, expected, tolerance)` | same, also fails on NaN                   |
| `REQUIRE(condition)`           | the test stops                                      |
| `test_log("x = %f", x)`        | a line shown when the test fails, or with `-v`      |

## Adding a parameter

1. Add the field with its default in the settings struct of its part (`PlayerSettings.hpp`, `Sun.hpp`...), or in `Params.hpp` when it has none.
2. Add one line in `Params::fields()` (`srcs/classes/Params.cpp`): name, type, help, limits.
3. Use it where it matters (`Simulation`, `Game`...).
4. `make params-example` to update `params.example.conf` (a test checks it is up to date).

Reading, checking, `--dump-params` and the logs of the headless runs come with it.

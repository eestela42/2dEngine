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

RTX 4070 SUPER, 1440x900, no vsync, a million walkers alive, 43 chunks around, the second half of a 20 s run:

| camera | one draw call for each chunk | **all the chunks in one call** |
|---|---|---|
| of the game (the crowd has not arrived yet) | 7.9 ms, 95% 12.1 | **4.8 ms**, 95% 9.1 |
| 250 blocks away, almost no fog, 180,000 walkers drawn | 30 ms, 95% 33 | **5.2 ms**, 95% 6.6 |
| the same without any walker | 36 to 39 ms | **5.2 ms**, 95% 5.8 |

- The walkers were never what was slow: 1,194 chunks were 1,194 calls, for the camera then for the 4 shadow maps.
  Now their meshes share one buffer (`ChunkMeshes.hpp`), and a view is one `glMultiDrawElementsIndirect`.
  The image is the same: 0.007% of the pixels change, on edges where the order of the chunks matters.
- A tick takes 2.5 to 6 ms of the GPU, 2.6 in the benchmark: when the card has not much to do it lowers its clocks
  (990 MHz instead of 2,800).

A fight around the player (`run.fight`, 20 shotgun shots per second, 2: and 4 bombs per second):

| walkers | fight | frame | dead |
|---|---|---|---|
| 6,000 | guns | 6.6 ms, 95% 8.0, worst 15.1 | 2,659 in 9 s |
| 30,000 | guns and bombs | 8.7 ms, 95% 10.5, worst 13.3 | 18,152 in 20 s |
| **a million** (999,000), all around the player | guns | 7.1 ms, 95% 9.4, worst 15.4 | 7,096 in 25 s |
| **a million** | guns and bombs | 9.5 ms, 95% 11.7, worst 18.0 | 12,352 in 25 s |

The two small fights take the same time with the walkers on the CPU (`entities.gpu = 0`), and the images show the same
fight: bullets, blood, bodies, shadows.

**One frame of 40 ms** came back in each run, always when the first walker died: the driver only finishes a shader when it is
first used. The bodies and the gas are now drawn once without a size in the first frame, during the loading. The worst frame
goes from 40 ms to 12 to 14 ms (a million, 159,000 drawn, guns and bombs). A new shader that is not used from the start needs the same.

**All of them in view.** The camera 750 blocks away, 999,000 walkers in a disc of 450 blocks, the whole land loaded: 1,000,088 entities
drawn, 7.7 ms per frame (95% under 10.8), with a tick of 3.5 ms on the GPU. In a disc of 300 blocks with most of them
burning: 11.8 ms, 12.7 without the fire, so the fire costs nothing to draw.

This crowd is so dense that the pushes take a third of the walkers more than 0.3 block away in each tick, some of them 4 blocks. The bullets looked
for them where they were before the pushes. Looking further around took up to 59 ms, not looking missed them. Now they are sorted again before the
bullets: 0.4 ms more when somebody shoots (368 ticks/s became 322), nothing when nobody does, and the dense crowd went
from 10.1 to 6.1 ms per tick.

To do it again, in a parameters file: `entities.count = 1000000`, `entities.radius = 675`, `world.render_distance = 43`,
`run.vsync = 0`, `run.seconds = 20`, `run.picture = image.ppm`.
WSL takes the AMD card by default: `MESA_D3D12_DEFAULT_ADAPTER_NAME=NVIDIA ./ft_miencraft --params file.conf`.

### Features added as stress tests

A million walkers, `make bench-gpu ARGS="1000000"`, RTX 4070 SUPER. 100 ticks per second need less than 10 ms.

| feature | tick | what it asks |
|---|---|---|
| before | 2.4 ms | |
| **kinds**: runners, brutes (`walkers.runners`, `walkers.brutes`, in %) | 2.6 ms, 385 ticks/s | bodies of different sizes and weights, `ARGS="--kinds 1000000"` |
| **attacks** (`walkers.damage`, `player.health`) | 2.6 ms, 383 to 390 ticks/s | an animation started by a distance, one number back to the CPU |
| **far flow field** (`walkers.flow_far`, 512 blocks) | 2.5 ms, 394 ticks/s | a big job on another thread, 4 MB sent to the GPU |
| **fire** (`walkers.burn_time`, `burn_damage`, `burn_spread`) | 2.7 to 3.3 ms, 302 to 369 ticks/s, 622,000 burning (2.9 to 3.1 ms without fire, the same minute: the machine was busy) | a state that goes from one neighbour to another, `ARGS="--fire 1000000"` |
| **spitters** (`walkers.spitters`, `spit_damage`, `spit_range`, `spit_every`) | 2.4 to 3.3 ms, 307 to 416 ticks/s (busy machine), 28,000 to 61,000 spits in the air. Its own pass: 0.05 ms | the walkers create entities on the GPU, `ARGS="--spit 1000000"` |
| **giants** (`walkers.giants`, in %) | 3.3 ms, 302 ticks/s with 1% (376 without, the same minute) | bodies wider than a cell of the grid, `ARGS="--kinds --giants 1000000"` |
| **puddles** (`walkers.puddle_time`, `puddle_damage`) | 2.8 to 3.1 ms, 326 to 356 ticks/s, the same without them. 53,000 spits in the air or on the ground, 28,000 without | tens of thousands of objects that stay, `ARGS="--puddles 1000000"` |

The puddles: a spit that misses stays on the ground, and hurts a player that stands in it.
- It is the same object as the spit: the way that is left goes under 0, and counts the ticks. No new list, no new pass.
- Many puddles hurt as one. On the GPU the first one that touches the player in a tick writes the number of the tick
  (`atomicExchange`), and the others see that it is done.
- `make test-gpu T=puddles` compares 200 ticks with a player that comes back on its way. It found that the puddles that were gone
  still hurt, without being seen: a player that never comes back would not have shown it.

All of them again, one after the other on a quiet machine: nothing 368 ticks/s, kinds 373, kinds and giants 320, fire 362,
spitters 404, far flow field 379. One run each: less than 5% between two lines means nothing.

**All of them at once** (`ARGS="--all 1000000"`): 3.4 ms, 292 ticks/s, 319,000 burning and 47,000 spits and puddles. Three runs end at the same
places. In the window with bombs and a dense crowd of a million, all in view: 11.7 ms per frame, 7.8 ms per tick on the GPU
(95% under 9.4, the worst 14). Close to the ground with 288,000 of them drawn: 17 ms per frame. The worst case is still
just under the 10 ms of the goal most of the time, not always: the pushes (4.3 ms) and the bullets (2 to 8 ms) are what is left to make faster.
Looking only at the cells along the way of a bullet was tried: the same results, no gain, so it is not there.

Then all the bullets look for who is on their way at the same time (`FIND` in `bullet.glsl`), and only what they do to them is still one bullet
after the other. The results are the same to the last bit, and in this dense crowd the tick goes from 7.8 to 6.7 ms, the worst one from
14 to 8.9 ms: **every tick is under 10 ms**. What is left is the pushes: 4.3 ms, 2.4 without the giants (see below).

The giants: 0.9 block of radius, 40 times the health of a walker, 6.6 times its weight and its blows.
- The grid only looked one block around. As soon as there was a giant, everybody looked 2 blocks around (`reach`): 25 cells and not 9.
  Now the giants also have a list of their own on the GPU, by cells of 4 blocks (`grid_giants.glsl`): a walker looks 1 block around, then in
  this list, and only a giant looks 2 blocks around. In a dense million the pushes go from 4.3 to 3.1 ms (2.4 without giants), the tick
  from 6.7 to 5.7 ms.
- The places are not the same as before to the last bit: the wide search also found two small walkers that the passes brought together
  from 2 blocks away. Without giants they were never found. With the old search and only this rule changed, the places are the same.
- Against the blocks they are not wider than a brute (`WALL_RADIUS`): the flow field goes through holes of one block, and a real
  giant would stay in front of them for ever. So its sides enter the walls that it walks along.
- `check` with 1% of giants: every walker at the same place on the CPU and on the GPU.

The exploders (`walkers.exploders`, `--burst`: 20%): who dies hurts everybody 2 blocks around, and kills others that explode too.
- The dead of a tick hurt in the next one. So a chain goes one step further per tick, whatever the order of the work, and the CPU and
  the GPU kill the same walkers in the same ticks (`gpu_bursts_chain_as_the_cpu`, 3,600 walkers).
- The bursts are in lists by cells of 4 blocks: a walker looks at 4 cells at most. Who is added first is luck, so only sums of
  integers and a maximum come out of a list. The cells are the ones of the world and not of the window: the window can move in between.
- They cost 0.05 ms per tick for a million, and nothing without exploders. With everything on, 535,000 walkers died in the benchmark: 322 ticks/s.
- The worst case, in the window: a dense million where everybody explodes and dies at the first touch. One bomb, and a wave kills
  914,000 of them in 14 s. The tick takes 5.10 ms on the GPU at the start of the wave (worst 5.72), 3.8 later (worst 5.1).
- The smoke is only for 40 of them per snapshot, and the bodies for the 512 last ones: a chain kills more than that in a tick.
- `bench-gpu check` has no exploders in its walk (nobody dies there): the comparison is the GPU test.

The rivals (`walkers.rivals`, % in a second camp, and `walkers.rival_damage`; `--rivals`: 50%): both camps want the player, and fight
when they meet. The second one has clothes of another color.
- The first pass of the pushes already looks at everybody who is close, so the fights are there too (`FIRST_PASS` in `push.glsl`),
  as the fire. Each walker adds what its enemies do to it, and only writes on itself: no lock, and a sum of integers has no order.
- The camp is not stored: it comes from the number of the walker (`camp_of`). For the display it is the last bit of the phase of the walk.
- A million, half in each camp: 376 ticks/s, 10.7 million deaths in the benchmark (each one comes back). With everything on: 370 ticks/s.
  This is not slower than one camp, because the dead leave holes in the crowd.
- They only fight who is on their way to the player, or look for each other: see the hunt.

The hunt (`walkers.hunt_range`, blocks, 8 at most; `--hunt`: 6 blocks and two camps): the rivals go to the enemies around them, and to
the player only when it is closer or when there is nobody.
- A million walkers cannot look at each other. So they are counted in cells of 4 blocks, for each camp: how many, and the sum of their
  places (`hunt.glsl`, `sys_camps` on the CPU). Then each one looks at its cell and the 8 around, and goes to the middle of the closest
  group. It is a sum of integers, so the order does not matter: 900 walkers hunt in the same way on both sides (`gpu_hunt_as_the_cpu`).
- They are counted before anybody moves, even out of a block (`sys_camps` is the first system). The CPU did it after, and half of the
  walkers of `bench-gpu check --hunt` went another way in the first tick. Now both sides are the same for 20 ticks. Then the last bits of
  the floats grow, because each one follows the others: a block of difference after 60 ticks. So `check` does not hunt any more.
- No new buffer: the cells of the grid are free until the walkers have moved.
- Against a wall it follows the way to the player for a moment, because that one goes around. It does not see the walls before.
- A million: 0.2 ms more, 373 ticks/s, 384 without. But 19.2 million deaths instead of 10.7. With everything on: 379 ticks/s.
- 4 blocks are always seen. Further than that, up to 8, it depends on where the walker is in its cell.

The poison (`bomb.poison_damage`, hp per second, `bomb.poison_time`, seconds; `--poison`: 50 and 20): a bomb leaves a gas that goes
around the walls and through the doors, and hurts who stands in it. The gas of the game was only something to look at.
- How much gas in each block, in a window of 256 blocks around the player (`Poison.hpp`). In a tick an 8th of the difference goes to each
  of the 4 blocks around, never through a wall. Only integers: nothing is lost, but what fades.
- The CPU does it, 0.04 ms, for its walkers and for the ones of the GPU: it is small, as the flow field. The GPU gets 128 KB in each
  tick with gas, and one pass reads the block of each walker (`poison.glsl`). So there is only one gas: the same for both, and for the display.
- 900 walkers die in the same way on both sides (`gpu_poison_as_the_cpu`), with stones and four bombs.
- A million: 0.08 ms more, 369 ticks/s, 380 without the gas, and 45,028 deaths instead of 15,042. With everything on: 374 ticks/s.
- Without gas it costs nothing: no pass, nothing is sent.
- In the window, the dense million with everything: a frame of 8.35 ms with the gas, 8.33 without.
- The bench starts its walkers far from the player: the first numbers of `--poison` had nobody in the gas. Now a 5th of them start close.
- Further than 128 blocks from the player there is no gas, a bomb there leaves nothing. It does not hurt the player.

Afraid of the poison (`walkers.wary`, %; `--wary`: 70% and the poison): they go around the gas. Not all of them, or a player who stands in
it would be safe.
- Each one looks at the gas in the 4 blocks around it, that gives the way to less gas. If its own way goes toward more, that part is taken
  off: it follows the side of the cloud. Straight at it: left or right, by its number.
- They feel the gas of the last tick, on both sides: the CPU moves the gas after the walk, so the GPU receives it after the walk too.
  A window for the walk and one for the damage, the player can go to another chunk between them (`gpu_poison_wary_as_the_cpu`).
- One walker that has to go behind a cloud loses 6.9 hp, and 25.2 through it (`poison_wary_walkers_go_around`).
- A million: nothing that we can measure, 340 ticks/s and 345 with the poison alone. All the runs of that day are 7% slower, with the
  code of the day before too. Few lives are saved there, 44,681 deaths and 45,028: they have 1 hp, and the crowd pushes them in.
- In the window, the dense million with everything: a frame of 9.36 ms, 9.26 without it, one after the other on the same slow day.
- They do not see the walls: against one they follow the usual way for a moment, even through the gas.

The leaps (`walkers.leapers`, %; `--leap`: 30%): each 3 seconds they leap for half a second, twice as fast, over the others.
- A leap only depends on the number of the walker and on the tick (`leap_tick`): nothing to remember, the same on both sides.
- In the air it touches nobody: no push, no fight, no fire, no healer. When it lands on others, the pushes take them apart. The bullets,
  the bombs, the poison and the walls do not change.
- On the GPU, asking each neighbour if it flies made the pushes 0.1 ms slower, even when nobody leaps. So the ones in the air are
  sorted in a cell of their own, after all the others (`FLIES_APART`): the pushes stop before it and never see them.
  Now it costs nothing without leaps, and the pushes are faster with them: 344 ticks/s, 332 without. Everything on: 348, 341 before.
- On the CPU their pairs are taken off the list after it was made.
- The pose has no room for one more number. The raise of the arms went from 0 to 2, where more than 1 is in the ground: now it starts at
  -1, and under 0 is in the air. In 8 bits 0, 1 and 2 are still exact.
- One that dies in the air falls from the ground, not from where it was. They leap in any place, not only close to the player.

The healers (`walkers.healers`, %, and `walkers.heal_power`; `--healers`: 10%), in light clothes: they give life to the ones of their camp that
they touch, up to the full life of their kind. Never to themselves.
- The life has a limit, so giving it one healer after another would depend on the order. The healers are counted first (`count_healers`
  on the CPU, `healed` in `push.glsl`), after the wounds of the same tick, and who has just died stays dead.
- They are found with the fights, by the first pass of the pushes: 0.2 ms more for a million. 329 ticks/s with them alone, 355 without.
  With two camps: 8.7 million deaths in the benchmark instead of 10.7, 370 ticks/s. With everything on: 373 ticks/s.
- The full life is not stored: the radius of a walker says its kind.
- For the display it is the last bit of the yaw, next to the one of the camp (`clothes_of`, `shaders/entity/clothes.glsl`).

The climb (`walkers.rise_time`, seconds, `--rise`: 2): the walkers come out of the ground when they appear, the arms first. Each one
waits up to the same time before it starts, so they do not all come together.
- Until it is out it does not walk, attack or spit. But it is there: it can be pushed, hurt, healed and killed, and its rivals fight it.
- Nothing more is stored: the time that is left is `stuck_time` under 0 (who does not walk is never stuck). In a pose it is in the byte of
  the arms: 0 to 1 the arms go up, 1 to 2 they are up and the walker is in the ground (`rise_raise`, `split_rise` in `pose.glsl`). So
  the arms of an attack have 7 bits now, and the mix of two ticks never jumps.
- A million that climb at the start: 368 ticks/s, 358 without. With everything on: 380 ticks/s, because who climbs has no way to look for.
- The healers were all spitters too: the same number chose both. It is another one now, so the places with `--all` are not the same as before.

The stagger (`walkers.stagger_time`, seconds, `--stagger`: 0.4): a bullet or an explosion stops a walker, that leans back then stands up
again. It loses its attack, and does not spit. The fights between the camps and the fire do not stop anybody.
- What stops it is the time of its red flash (`hurt_time`), only longer. The push of an explosion still moves it.
- Nothing more in a pose: the flash goes from 1 down to 0.72 (`hurt_light`), and the display makes an angle from it (`stagger_lean`).
  Far away the pictures lean as the ones of the dead bodies do.
- Whoever is hit again before the end starts again: a gun that shoots fast enough holds a walker for ever.
- A million and 1,000 bullets per tick: 216 ticks/s, 215 without the stagger. With everything on: 378 ticks/s.

The bodies (`walkers.bodies_time`, seconds, `--bodies`; only with the walkers on the GPU): the ragdolls of the CPU are 512 at most, and a chain
kills thousands of walkers in a tick. The others disappeared.
- Closer than 24 blocks from the player it is still a ragdoll. Further, or when the list of the deaths is full, the GPU keeps a body
  (`body.glsl`): it flies, slides, stops at the walls, falls on its face or on its back, a bomb throws it, then it sinks in the ground.
- It is drawn as a walker that leans (`MODEL_BODY`): the same 16 bytes, where the light is the height and the arms are the angle.
- Far away it uses the pictures of a standing walker: the view turns around the body, not the body, then the square falls with it.
- There is a place for each walker, so a million bodies at most. It must be on when the game starts: 80 MB of the card, nothing when it is off.
- With 886,000 dead in 14 s, all in view: 0.2 ms per tick, and the frame goes from 9.5 to 10.0 ms with a million things drawn.
- They do not touch each other: they can lie at the same place. And they stay on the ground, not on the blocks.

Bullets by thousands (`--bullets N`, in each tick), with everything on:

| bullets per second | before | now |
|---|---|---|
| 160 | 0.9 ms for the bullets, 320 ticks/s | 0.5 ms, 349 ticks/s |
| 2,000 | 1.7 ms, 255 ticks/s | 0.7 ms, 327 ticks/s |
| 20,000 | 11.1 ms, 80 ticks/s | 2.6 ms, 213 ticks/s |

"Before" for the two last lines is with room for 16,384 of them, but one after the other. Before that, 1,024 was the most.

The spitters: a part of the walkers spit where the player is. A block stops it, and the player can walk away.
- Who spits in this tick only depends on the slot and on the tick: no state in the walker, nothing to remember.
- A new spit takes the next place of a ring of 65,536, whoever comes first. The order is luck, but nothing depends on it:
  only the sum of the hits goes back to the CPU.
- A spit is lost when 65,536 others start while it flies: then two runs are not exactly the same any more. It takes a range of
  more than 60 blocks with 200,000 spitters around the player and no stone.
- `check` with 1,000 walkers: 621 hits on the CPU, 620 on the GPU. One of them saw the player just along the corner of a block,
  and the last digit of a float decides.

The fire: a bomb starts it, a walker that burns gives it to who touches it, loses health, and glows.
- The first pass of the pushes already looks at who touches who: the fire is one more test there, not one more search.
- Who burns is read when the bodies are sorted (one bit in the sorted body), so a fire goes one walker further per tick,
  never more. Without this the order of the work would decide how far it goes, and it is never the same on a GPU.
- `check` burns 4,000 walkers on both: the same ones burn in the same ticks.

The far flow field: with a million, most walkers are further than the 128 blocks of the first field. They went straight, and
stayed behind the first long wall. The second one covers 1042 x 1042 blocks and takes many ticks to make, so:
- the tick only copies the walls (32 bytes per chunk), a thread does the rest in a field that nobody reads;
- it is used exactly 8 ticks after its start, not when it is ready: the same game always gives the same walkers;
- the player has to go 8 blocks away, or the world to change, before another one is made. The first field stays exact.

An attack is a counter of ticks in each walker: the arms go up, come down, and the blow counts if the player is still there.
On the GPU it is in the bits next to the blocked axes, and the arms are in the byte of the pose that was the height (always 0 for a walker).
The CPU only receives the sum of the blows since the start: with a lost or late event nothing is lost.

What the kinds taught:

- The weight comes from the real radius, not from the one that squeezes: or who squeezes gets light, and a crowd that is
  stuck never calms down (`stress_crowd_settles`).
- What a new walker is must only depend on its slot. The order of the slots freed in the same tick is luck, so a kind taken
  from its number of birth made two runs different.
- Looking for the real radius of each neighbour with its id cost 0.6 ms. It is in the sorted body now, and the squeeze is in the
  bits that the id does not use.
- Two radii together must stay under 1 block: the grid only looks one block around. A bigger monster needs another way.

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

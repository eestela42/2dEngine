# Gas: smoke, fire, dust, clouds

Code: `Gas.hpp/.cpp` (where the gas is), `GasRenderer.hpp/.cpp` (OpenGL), `shaders/gas/`.

A gas is made of puffs: soft balls that move, grow and vanish. For each pixel, the shader goes through the ball in
10 steps and adds what it meets, with 3D noise to tear it. Together, the balls look like one volume.

```cpp
gas_puff(gas, GAS_STEAM, position, 1);              // one puff, 1 block wide
gas_burst(gas, GAS_DUST, position, 2, 20);          // 20 puffs in all directions
gas_source(gas, GAS_SMOKE, position, 1, 15, dt);    // a chimney: each frame, 15 puffs per second
gas_explosion(gas, position, &blast);               // fire, smoke and dust, in the disc and in the cross
gas_gunshot(gas, muzzle, direction);                // the flash of a gun
```

Try them in the *Gas* menu.

**Add a gas:** a name in `e_gas` and a line in `g_gases` (color, opacity, how long it lives, how fast it rises...).
It is in the menu too.

The smoke of the fuses, the explosions and the dust of the bullets come from the ECS, in `gas_follow_ecs`.

## Good to know

- There are at most `GAS_MAX` puffs. When it is full, a new one takes the place of another.
- It is drawn after everything solid, the furthest balls first.
- It goes through the blocks, and casts no shadow.

## The poison

All of this gas is only something to look at, but one: the poison of the bombs (`bomb.poison_damage`). It lives in the ECS, in
`Poison.hpp`, and hurts the walkers. `gas_follow_ecs` takes it from the snapshot, and `poison_look` draws a ball for each 2x2 blocks,
the 4096 thickest ones.

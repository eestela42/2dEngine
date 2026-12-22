# The player: character and guns

## The character

Code: `PlayerAnimation.hpp/.cpp` (the movements), `EntityModels.cpp` (the shapes),
`shaders/entity/animation.glsl` (turns the limbs).

It is made of rounded parts, each with a material: see [look.md](look.md).
Each frame, `player_anim_update` looks at where the player really is. So the legs follow the real speed, and
they stop against a wall. `player_anim_body` then gives the angles of the arms, the body and the head.

| animation | when |
|---|---|
| breathes, looks around | it does not move |
| walk, run | from its speed: runs above 10 to 25 blocks per second |
| bends down | a bomb was placed |
| gun low / in front | nothing / for 0.6 s after a shot |
| recoil, reload | from the state of the gun |

`objects.player_model = object3d/42.obj` in `params.conf` puts a 3D object in place of the character, without
animations and without a gun in the hands (it still shoots).

**Add an animation:** what it remembers in `t_player_anim`, how it changes in `player_anim_update`, what it does
to the body in `player_anim_body`.

## The guns

Code: `Guns.hpp/.cpp`. All the numbers of a gun are on its line of `g_guns`,
and `params.conf` can change them: `guns.rifle.delay = 0.03`.

What happens on a click:

1. `Game::aimWithMouse` finds the point under the cursor, at the height of the bullets
2. `Player::useGuns` asks `guns_update` if a shot goes out (magazine, reload, time since the last one)
3. `ecs_send_shot` gives it to the ECS, which makes the bullets in its next tick
4. `Game::updateGas` sees that the number of shots changed: flash at the end of the gun

- An empty magazine reloads alone. Changing gun cancels a reload.
- The fire rate does not depend on the fps.
- Bullets start from the center of the player: a gun can't shoot through a wall it is touching. They are only
  *drawn* from the end of the gun (`t_shot.muzzle`).
- They fly at `GUN_HEIGHT`, lower than the walls (1 block) that stop them.

**Add a gun:** a name in `e_gun`, a line in `g_guns`, its parts in `g_gun_parts` (`EntityModels.cpp`).
The wheel and the display at the bottom of the screen find it alone.

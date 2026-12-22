# The player: character and guns

| to change | file |
|---|---|
| a gun, all of it | `GunList.cpp` |
| the clothes, the shape of the body | `PlayerModel.cpp` |
| a movement | `PlayerAnimation.cpp` |
| the bones, how an arm bends | `Skeleton.cpp` |
| when a gun shoots, reloads | `Guns.cpp` |

## The character

Each frame:

```
where the player is  ->  t_player_anim  ->  t_stance            ->  bones     ->  shaders/player
                         what goes on       where hands, feet       matrices      parts on their bone
                                            and gun are
```

**An animation never sets the angle of an arm.** It says where the hand is. `skeleton_pose` finds the elbow: an arm is
a triangle with 3 known sides. The knees are the same. So a hand on a gun stays on it when the player walks,
leans or runs.

| animation | when |
|---|---|
| breathes, looks around | it does not move |
| walk, run | from its real speed: runs above 10 to 25 blocks per second, stops against a wall |
| legs go backwards or to the side | it aims elsewhere than where it walks |
| knees and back bend, left hand on the ground | a bomb was placed |
| gun low / in front | nothing / for 0.6 s after a shot |
| recoil, reload (left hand to the belt), change of gun | from the state of the gun |

`objects.player_model = object3d/42.obj` in `params.conf` puts a 3D object in place of the character, without
animations and without a gun in the hands (it still shoots).

**Add an animation:** what it remembers in `t_player_anim`, how it changes in `player_anim_update`, and a function that
moves the hands, the feet or the back in the `t_stance`, called by `player_anim_body`.

**Change the clothes:** the parts in `PlayerModel.cpp`. A part is a rounded box, a material and a bone.

## The guns

`GunList.cpp` has one block per gun: its numbers, its parts and its anchor points.

| anchor point | what goes there |
|---|---|
| `right_hand` | the right hand, on the grip |
| `left_hand` | the left hand |
| `muzzle` | the bullets and the flash come out of it |

**How many enemies a bullet goes through:** `pierce`, the last number of its line. `{5, 7, 50}` = 50% of the bullets go
through 5 to 7. In `params.conf`: `guns.rifle.pierce = 5 7 50`.

`hold` is where the right hand is when the player aims. Closer to the body, the arms bend more.
`twist` turns the chest: more for a long gun, so the left hand reaches the front.

**Add a gun:**
1. a name in `e_gun` (`GunList.hpp`)
2. a block in `g_guns` (`GunList.cpp`), for example a copy of the closest gun
3. `make test T=gun`: it says if a hand can not reach its anchor
4. `make params-example`

The wheel, the menu, the display and the parameters (`guns.<name>.damage`...) find it alone.

What happens on a click:

1. `Game::aimWithMouse` finds the point under the cursor, at the height of the bullets
2. `Player::useGuns` asks `guns_update` if a shot goes out (magazine, reload, time since the last one)
3. `ecs_send_shot` gives it to the ECS, which makes the bullets in its next tick
4. `Game::updateGas` sees that the number of shots changed: flash on the muzzle

- An empty magazine reloads alone. Changing gun cancels a reload.
- The fire rate does not depend on the fps.
- A bullet *hits* from the center of the player: a gun can't shoot through a wall it is touching. It is *drawn* from the
  muzzle (`t_shot.muzzle`), and goes down to `BULLET_HEIGHT` during its first tick.
- `BULLET_HEIGHT` is lower than the walls (1 block) that stop the bullets.

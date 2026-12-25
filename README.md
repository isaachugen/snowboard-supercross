# Cornice Rush (working title)

An original arcade snowboard racer for macOS. See `PLAN.md` for the full plan.

**Status:** the movement math is tested without Unreal (`Tests/run.sh`). The
controller test compiles and runs on a Mac. The snow run also works on a Mac (commit 136161e).

## Start

```
Scripts/mac.sh check        # Shows Unreal, Xcode, macOS and free disk space
Scripts/mac.sh slope        # Snow movement on a grey course. Works with a keyboard
Scripts/mac.sh controllers  # Split screen controller test
Scripts/mac.sh package      # Makes a Mac app in Packaged/
```

The script uses the newest Unreal 5 version in `/Users/Shared/Epic Games`.

## Controls

| Action | Keyboard (player 1) | Modern gamepad (default) | Classic gamepad |
|---|---|---|---|
| Steer | A, D | Left stick or D-pad | Left stick or D-pad |
| Crouch, then jump | Hold, then release Space | Cross | Cross |
| Tuck for speed (turns are slower, no jump) | W | Left stick or D-pad up | Left stick or D-pad up |
| Spin and flip in the air | Arrow keys | Right stick | Left stick or D-pad |
| Grab in the air (see Grabs) | Q = L1, E = R1 | L1, L2, R1 | L1, L2, R1, R2 |
| Boost on the snow | Left Shift | R2 | Square |
| Restart the run | R | Triangle | Triangle |
| Change gamepad layout | Tab | Options / Start | Options / Start |
| Debug menu | M | Create / Select | Create / Select |

## Courses

All courses are original. Change the course in the debug menu, or set `StartCourse` in `Config/DefaultGame.ini`.

| Course | Idea |
|---|---|
| Test Slope | Simple slope for feel tests |
| Larch Run | Fast forest valley. A ridge divides it two times: rails on the left, jumps on the right |
| Blue Hollow | Narrow glacier canyon. The high sides work as a natural pipe |
| Hammer Ridge | Steep ridge with large drops and the widest jumps |

Rails catch the board when you land on them or ride onto the start. Linked tricks make a combo.
The combo is counted after 3.5 s on the snow without a trick, at up to 4 times the points. A crash loses it.
The side of a rail is solid: a slow touch pushes you away, a fast one is a crash.
A full boost meter starts a RUSH: 10 s of unlimited boost. Tricks make it longer. Rails and air stop its clock.
Trees, ice and rocks at the sides cause a crash.

## Debug menu

Press M. The run stops while the menu is open. Up and Down select, Left and Right change, Enter starts an action.
It can change the course, move along it, change the game speed, give unlimited boost, stop crashes and show numbers.
It also changes the feel values. A `*` shows a changed value. "Save feel values" writes `Saved/DebugTuning.txt`,
and the game loads that file at the next start.

## Grabs

| Button | Grab | Button | Grab |
|---|---|---|---|
| L1 | Mute | R1 | Indy |
| L1 + steer forward | Nose | R1 + steer back | Tail |
| L1 + steer back | Melon | R1 + steer forward | Stalefish |
| L2, or L1 and R1 together | Method | R2 (Classic only) | Indy |

The rider keeps the first grab until you release the button. All grabs give the same points.

## Models

`Scripts/mac.sh` imports the models in `Art/models` and the textures in `Art/textures` into `/Game/Generated`.
It does this again when one of these files changes. If a model is missing, the game uses simple shapes.
To see problems, search the log for `SNOW ART`.
The models come from code: `python Art/make_models.py` (needs `pip install bpy`). `python Art/render_sheets.py FOLDER` makes check pictures.

## Slope test

Poles: blue = course edge, red = ramp, green = finish.
Hold Space on a ramp and release it near the red poles. Stop the spin before you land.
All feel values are in `Tuning`, at the top of `Source/SnowboardSupercross/RiderSim.h`.

**Charge a trick:** hold a spin, flip or grab on the snow for half a second before the jump.
The body twists while it charges. The trick then starts at once with extra speed, both from a
jump and when you ride off an edge. In the Classic layout, hold Cross to charge.

## Controller test (when you have the gamepads)

1. Two PS5 controllers by USB. Each must move only its own box.
2. Two PS5 controllers by Bluetooth.
3. One PS3 controller by USB, then by Bluetooth, together with one PS5 controller.
4. Three PS5 controllers: set `LocalPlayers=3` in `Config/DefaultGame.ini`.

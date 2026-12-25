# Project plan: "Cornice Rush" (working title)

An original arcade snowboard racer for macOS, for two players on one Mac.
Status: plan only. No game code exists yet.

## 1. Two tracks

| Track | Purpose | Method |
|---|---|---|
| A. Play the originals | Play SSX on the Mac | Emulator + a disc that you own |
| B. Build a new game | Get the same type of fun in a native app | Original game in Godot 4 |

Track B is not a copy of SSX. It uses its own name, riders, courses, art, trick
names, interface and music. It uses general features of the genre: high speed,
large jumps, a boost meter, rails and downhill races.

## 2. Track A: play the originals

SSX Tricky (2001) and SSX 3 (2003) were released on PS2, Xbox and GameCube.
The PS3 game is SSX (2012). Find out which game you have before you select a tool.

| Disc | Emulator | Status |
|---|---|---|
| GameCube: Tricky or 3 | Dolphin | **Try first.** Runs natively on Apple Silicon. Tricky has a bug report for slowdown at launch; its current state is not checked |
| PS2: Tricky or 3 | PCSX2 | Native Apple Silicon build not confirmed. ARMSX2 is a community fork that states native arm64 support |
| PS3: SSX (2012) | RPCS3 | Highest risk. Its wiki reports that performance decreases during play |

GitHub also has community recompilation projects (for example
`GiZcesi/OpenTricky` and `koenhendriks/SSX3-recomp`). Their descriptions tell
you to supply your own disc, or show a Windows target. Mac support is not checked.

Use your own disc. Do not put disc files or extracted game files in this repository.

## 3. Track B: engine

**Decision: Godot 4, GDScript, with Terrain3D.**

| Option | For | Against |
|---|---|---|
| **Godot 4** | Free, MIT licence, arm64 Mac build, small, text files work well with git | Fewer ready-made assets |
| Unreal 5 | Best graphics | Large, slow builds, binary files |
| Unity | Large asset store | Account and licence terms, heavier project |
| Bevy (Rust) | Fast, all code | No mature editor for courses |
| Extreme Tux Racer (fork) | Complete downhill game | GPL, old renderer, no trick system |

Version rule: Terrain3D 1.0.2 documents support for Godot 4.4 to 4.6 "and
possibly later". Godot 4.8 is the newest version found. Start on **4.6.x** and
upgrade only after Terrain3D documents support.

### Existing projects to study
Check each licence before you use code. A repository with no licence is read-only reference.

- `ethanplusai/downhill` (MIT): native snowboard game for Apple Silicon. Closest match; examine it first.
- `mrbid/Snowboarder` (MIT): small, simple 3D game.
- `TokisanGames/Terrain3D` (MIT): terrain.
- `DanilKhmyrov/godot-active-ragdoll` (MIT): crashes and falls.
- `drodin/extremetuxracer` (GPL-2.0): downhill physics, reference only.

## 4. Assets

| Need | Source | Licence (confirm at download) |
|---|---|---|
| Snow, rock, ice textures | ambientCG, Poly Haven | CC0 |
| Sky and light (HDRI) | Poly Haven | CC0 |
| Trees, rocks, props | Quaternius, Kenney | CC0 |
| Rider body and base animation | Quaternius Universal Animation Library, or Mixamo | CC0 / free in games; do not share raw Mixamo files |
| Snowboard, rails, ramps, gates | Make in Blender | Ours |
| Trick poses | Make in Blender | Ours |
| Wind, board and crash sounds | Sonniss GDC bundles, Freesound | Royalty-free / differs per file |
| Music | Your own tracks, or CC0 / CC-BY tracks | Record each one |

Record each file in `assets/CREDITS.md`: name, URL, author, licence, date.
Keep raw Mixamo files out of git if the repository is public.

## 5. Technical design

**Rider physics (highest risk).** Use a custom controller, not a free rigid body.
- Use a `CharacterBody3D` with ray casts at the nose and tail to find the slope.
- Ground: gravity along the slope, low drag along the board, high grip across it.
- Carve: the edge angle sets the turn radius. A tight carve loses speed.
- Air: spin and flip rates come from input. Slow the spin near the ground to help landings.
- Landing: compare the board direction with the velocity and the slope. Result: clean, unstable or crash.
- Rails: a `Path3D` curve. Lock to the curve when the rider is near and the angle is correct.
- Run physics at 120 Hz to prevent missed contacts at high speed.
- Keep all tuning values in one resource file, so that you can change them during play.

**Game loop.** Tricks fill a boost meter. Boost gives speed. Speed gives larger jumps.
Repeated tricks give fewer points. A crash removes part of the meter.

**Courses.** Terrain3D gives the mountain. A main spline gives race progress,
position, reset points and the AI line. Add side routes with separate splines.

**Two players.** Two `SubViewport` nodes, one per player, with one gamepad each.
Design for this from milestone 1; it is difficult to add later.

**Performance target.** 60 fps in split screen on your Mac.

```
project.godot
scenes/   rider, course, ui, race
scripts/  rider, tricks, race, ai, camera
data/     tuning, tricks, riders
assets/   models, textures, audio, CREDITS.md
tests/    trick score, landing and race order tests
```

## 6. Controls and gamepads

The default layout follows the classic PS2 pattern, so your hands already know it.
Action names in the game are ours.

| Input | On snow | In the air |
|---|---|---|
| D-pad or left stick | Steer; pre-wind a spin or flip while crouched | Spin and flip |
| Cross (hold, then release) | Crouch, then jump | - |
| Square | Boost; recover after a crash | Tweak the grab |
| L1, L2, R1, R2 | Push a rival | Grab; combinations give other grabs |
| Right stick | Board press | - |

A PS2 controls guide confirms the snow column. The grab and tweak inputs come
from a guide to the PS3 version. Check both against your game manual.
All buttons can be changed in the menu.

**Library: SDL3** (zlib licence). Do not write or fork a DualShock 3 driver.
SDL3 already has one, and its documentation shows it on by default on macOS.
SDL3 also supports DualSense (PS5) controllers.

**Not confirmed:** whether Godot on macOS uses the SDL3 PS3 driver. Test this first:
1. Connect each gamepad by USB, then by Bluetooth. Print all button and axis values in Godot.
2. If the DualShock 3 fails, add a small GDExtension that reads gamepads through SDL3.
3. Send both paths to the same input actions, so that game code does not change.

Test in an exported app. Users report gamepad faults in the embedded editor window on macOS.
Do not use pressure-sensitive buttons or the touchpad for necessary actions.
Vibration is optional.

## 7. Milestones

Do each milestone in order. Do not continue until the exit test passes.

| # | Build | Exit test |
|---|---|---|
| 0 | Godot project, Mac export, gamepad input | App opens on your Mac; a DualShock 3 and a DualSense each move a box at the same time |
| 1 | Grey slope, carve, jump, land, chase camera, split screen | You and your dad play for 10 minutes and want to continue |
| 2 | Spins, flips, grabs, score, boost, crash | You can link jump, trick, boost, jump |
| 3 | Rails and one complete grey course, 2 to 3 minutes long | No places where the rider gets stuck |
| 4 | Race rules, timer, reset, 4 AI riders | A full race finishes with correct positions |
| 5 | Rider models, animation, snow spray, trails, sound, music | 60 fps in split screen |
| 6 | Menus, 4 riders, 3 courses, saved records | Full session without the editor |

Milestone 1 is the most important. If the movement is not fun on a grey slope,
better art will not correct it.

## 8. Risks

| Risk | Action |
|---|---|
| Movement does not feel good | Tune at milestone 1 before any art work |
| Scope becomes too large | One course until milestone 5 |
| DualShock 3 does not work in Godot | Test at milestone 0; use the SDL3 extension |
| Terrain3D and Godot versions do not agree | Pin both versions |
| Fast rider goes through the terrain | 120 Hz physics and swept ray casts |
| Trick animation takes too long | Blend a few poses in code, not one clip per trick |
| macOS blocks an unsigned app | Build on the Mac that runs it, or use ad-hoc signing |

## 9. Open questions

1. Which Mac do you have (chip, memory, macOS version)?
2. Which discs do you own, and for which console?
3. How many DualShock 3 and DualSense gamepads do you have? USB or Bluetooth?
4. Do you want realistic or stylized art? Default: stylized.
5. Do you want races, trick scores, or free ride first? Default: races.
6. Do you know Godot, Blender or GDScript?

## 10. What was not checked

The cloud session could not open most websites or read other GitHub repositories.
Facts here come from search results and repository descriptions. Confirm
emulator compatibility, licences and version support on the official pages.

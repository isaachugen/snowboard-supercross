# Project plan: "Cornice Rush" (working title)

An original arcade snowboard racer for macOS, for two players on one Mac.
Status: code for the controller test (0) and the snow movement (1) is written. The movement math
passes its tests. The controller test runs on the Mac; the snow code is not confirmed there yet.

## 1. Two tracks

| Track | Purpose | Method |
|---|---|---|
| A. Play the originals | Play SSX on the Mac | Emulator + a disc that you own |
| B. Build a new game | Get the same type of fun in a native app | Original game in Unreal Engine 5 |

Track B is not a copy of SSX. It uses its own name, riders, courses, art, trick
names, interface and music. It uses general features of the genre: high speed,
large jumps, a boost meter, rails and downhill races.

## 2. Track A: play your SSX (2012) disc

You own SSX for PS3, so the tool is **RPCS3**. It has native arm64 Mac builds.

- Dump your own disc and keep the files out of this repository.
- The RPCS3 wiki reports that performance decreases as you continue to play. It recommends default settings.
- No result was found for this game on an M4. One user with an M4 Pro reported that no games ran.
- A new graphics driver (KosmicKrisp) needs macOS 26 or newer.

The PS3 is broken, so RPCS3 is the only way to play your disc now. A Mac has no disc drive:
you need a USB Blu-ray drive that can read PS3 discs. Check the RPCS3 list of compatible
drives before you buy one. Do not depend on this track.

## 3. Track B: engine

**Decision: the Unreal 5 version already on the Mac, C++ for logic, Blueprints for assets and tuning.**
This replaces the first choice (Godot 4), because realistic art is now the target.

| Item | Unreal 5 | Godot 4 |
|---|---|---|
| Realistic snow, light and terrain | Strong tools included | Much more work by hand |
| Ready-made assets and add-ons | Many on Fab | Few |
| Rider animation | Control Rig, motion warping, ragdoll included | Basic tools |
| 16 GB memory | **Tight** | Comfortable |
| Two gamepads on a Mac | **Forum reports of faults** | Not tested |
| Work from a cloud session | Text edits to C++ only | Can also run tests |

**Version:** the project file names 5.9; change it if a different version is installed.
There is not enough disk space for a second engine. The add-ons found list support
up to 5.8, so confirm 5.9 support before you buy one.

**Disk space (50 GB free):** keep at least 15 GB free. Delete `Intermediate/`,
`Saved/` and `Packaged/` when space is low. Import only the Fab assets that you use, at 2K.

**Mac setup:** Epic recommends Xcode 26.1.1. Do not install Xcode 26.4; Epic
says that it is not compatible. Epic's page recommends an M3 or newer processor.

**Limits for M4 with 16 GB**
- Epic lists Nanite and Virtual Shadow Maps as beta on M2 and newer, and hardware
  ray tracing for Lumen and MegaLights as experimental. Do not depend on them.
- Start with Lumen off, baked or simple light, and normal LOD meshes. Add one feature at a time and measure.
- Use 2K textures. Use 4K only for the riders and the near snow.
- Use World Partition, so that only part of the mountain is in memory.
- Close other apps when you compile or build shaders.
- Use Git LFS for `.uasset` and `.umap` files.

**Fallback:** if milestone 0 fails, go back to Godot 4.6 with Terrain3D.

### Fab add-ons to examine
No snowboard system was found. These are the nearest:
- Epic Skateboarding Engine: carve, jump and grind.
- Single-Wheel Board Arcade Riding System: UE 5.8, 28 rider and board animations.
- Futuristic Hoverboard system: UE 5.8.

Use them for animation and ideas. Write our own snow movement. Examine price,
Mac support and Fab licence before you buy. Do not put Fab files in a public repository.

### Existing projects to study
Check each licence before you use code. A repository with no licence is read-only reference.

- `ethanplusai/downhill` (MIT): native snowboard game for Apple Silicon. Closest match; examine it first.
- `mrbid/Snowboarder` (MIT): small, simple 3D game.
- `drodin/extremetuxracer` (GPL-2.0): downhill physics, reference only.

## 4. Assets

**Order:** use grey boxes and simple shapes first. Replace them with realistic art at milestone 6.
This lets you change courses quickly while you tune the movement.

| Need | Source | Licence (confirm at download) |
|---|---|---|
| Snow, rock, ice textures | ambientCG, Poly Haven | CC0 |
| Sky and light (HDRI) | Poly Haven | CC0 |
| Trees, rocks, props | Quaternius, Kenney | CC0 |
| Test rider and base animation | Unreal mannequin, or Mixamo | Free in games; do not share raw Mixamo files |
| Final realistic riders | MetaHuman, with clothing made in Blender | Epic terms |
| Realistic rocks, trees, snow | Fab, including Megascans | Differs per item; some cost money |
| Snowboard, rails, ramps, gates | Make in Blender | Ours |
| Trick poses | Make in Blender | Ours |
| Wind, board and crash sounds | Sonniss GDC bundles, Freesound | Royalty-free / differs per file |
| Music | Your own tracks, or CC0 / CC-BY tracks | Record each one |

Record each file in `assets/CREDITS.md`: name, URL, author, licence, date.
Keep raw Mixamo files out of git if the repository is public.

## 5. Technical design

**Rider physics (highest risk).** Use a custom controller, not a free rigid body.
- Write a C++ `UPawnMovementComponent` with sweeps at the nose and tail to find the slope.
- Ground: gravity along the slope, low drag along the board, high grip across it.
- Carve: the edge angle sets the turn radius. A tight carve loses speed.
- Air: spin and flip rates come from input. Slow the spin near the ground to help landings.
- Landing: compare the board direction with the velocity and the slope. Result: clean, unstable or crash.
- Rails: a `USplineComponent`. Lock to the curve when the rider is near and the angle is correct.
- Run physics at 120 Hz to prevent missed contacts at high speed.
- Keep all tuning values in one Data Asset, so that you can change them during play.

**Game loop.** Tricks fill a boost meter. Boost gives speed. Speed gives larger jumps.
Repeated tricks give fewer points. A crash removes part of the meter.

**Courses.** An Unreal Landscape gives the mountain. Make the height map in Blender. A main spline gives race progress,
position, reset points and the AI line. Add side routes with separate splines.

**Two players.** Use Unreal's built-in split screen, with one local player per gamepad.
Design for this from milestone 1; it is difficult to add later.

**Performance target.** 60 fps for one player and for split screen at 1080p. Use upscaling. If split screen is too slow, decrease its quality first.

```
SnowboardSupercross.uproject
Source/     Rider, Tricks, Race, AI, Input (C++)
Content/    Riders, Courses, UI, Audio, Data
Plugins/    SDLGamepad (if necessary)
Art/        Blender source files
CREDITS.md
```

### Feel target: SSX (2012) on PS3

We match the general feel by play and measurement. We do not copy its code, data,
courses, characters, art or audio. These notes come from memory: confirm them on the PS3.

| Quality | Target for our game |
|---|---|
| Speed | Very fast early in the run; boost is clearly faster |
| Air | Long, high jumps with time for several tricks |
| Rotation | Quick to start; easy to stop for a landing |
| Landing | Forgiving; only a clearly wrong angle causes a crash |
| Steering | Quick response, with wide and stable carves at high speed |
| Rails | Strong help to lock on |
| Flow | Few full stops; quick recovery |

### Facts found about the PS3 game (written sources)

- Standard layout: left stick steers and spins; right stick jumps and does grabs; boost is on the right trigger.
- Shoulder-button grabs are also available. One preview preferred Cross to jump.
- Boost works on the ground only. Boost on the ground is almost always faster than time in the air.
- Two-button grabs give about 1.5 times the points and boost, but take longer.
- Pre-wind: hold the direction opposite to the spin or flip before the jump.
- A review reports an almost constant 60 fps.

Result for our game: offer two layouts, **Modern** and **Classic** (see section 6). Each player selects one. Boost works on the ground only.

Sources: https://kb.speeddemosarchive.com/SSX_(2012),
https://www.trueachievements.com/game/SSX/walkthrough/2,
https://www.gamesradar.com/uk/ssx-review

### Research for courses and scoring

From the SDA page above (read in full):
- Holding forward adds about 25 km/h and makes turns harder. Our tuck does the same.
- A full meter gives unlimited boost until the player stops doing tricks. Some boost stays at the end.
- Rails keep that state and often renew it. A nose or tail press on the snow also makes it longer, but costs speed.
- Trick points depend on hold time, trick type and rotation. Flips give more than spins.
- Trick events have four riders, or one rival. Each AI rider has a few fixed scores, and its route shows which one.

From search summaries of reviews (not read in full): players liked rewind and the speed. Complaints: tracks that look
plain, too many rails, special-gear levels, and pits that end the run.

Our rules from this: each course has one clear idea and colour; every side route gives a different reward; rails are
few and placed on purpose; no pit ends a run; no gear is necessary. Air steering is small and helps with bends.
Next ideas: board presses, rewind, 3 AI rivals, target scores and medals.

### Trick charge (player request)

Hold a spin, flip or grab before take-off to charge it. At take-off the rotation starts at once,
up to 1.7 times the normal speed, then the extra speed fades. It works for jumps and for edges.
Values: `WindTime`, `WindBoost` and `WindFade` in `RiderSim.h`.

### Changes from the first play test

The player's opinion has priority over the measured values below.
- Cruise speed is now near 150 km/h. A tuck (hold forward) gives about 25 km/h more, but turns are slower.
- A charged jump also adds forward speed, most at a ramp lip, with a short camera effect.
- The landing assist only continues in the direction of the spin. Up to 40 degrees past a safe spin angle
  (45 for a flip) it stops. Past that, it finishes at the next safe angle.
- Second play test: the tuck was too weak and the player used boost (Shift) as the tuck. The tuck now has its
  own push, a low and near camera, shake and a clear label. After 2 s: 178 km/h with tuck, 146 without.
- A flip always goes over the take-off direction, also during a spin. The rider rotates around the middle
  of the body. A spin and a flip together give 1.5 times the points.
- The snow is a real surface that the board presses down. Ramps have an ice wall with icicles below the lip.
- Third play test: the spin was a little too fast. Spin and flip speed went from 650 to 540 degrees per second.
  Tuck, shake, combined rotation, grooves and ice were good.
- Fifth play test: the movement "feels pretty good", so keep the values. The player wants real tricks and better
  graphics before the next play test. Tricks.h has the grabs, rail moves, signature tricks and trick names.
  Art direction: realistic world, graffiti lettering for tricks.
- Fourth play test (Larch Run): rails and air steering are good. Changes: less launch (JumpMax 11 to 9, LaunchLip
  6 to 4). The side of a rail is solid: a slow touch is a bump, a fast one a crash. A combo gives up to 4 times
  the points, not 10. A landing during a fast spin must be more exact. The player wants a realistic look, a real
  end of the mountain and better mountains in the distance.
- A crash costs 1000 points, and the trick before the crash still counts as a repeat.
- The mountains now come from real elevation data, bent and edited into our own courses. The snow goes on after the
  finish into a flat valley, where deep snow stops the rider. Dark rock on the steep sides is in the vertex colour alpha.

### Timing measured from video

The PS3 is broken, so these values come from one official New Zealand gameplay clip
(Internet Archive, `youtube-2D7kLkJhyjU`, 30 fps). Its display shows time, speed and distance.
Only the timing is used. The clip is not in this repository, and no content from it goes into our game.

| Quantity | Measured | Start value for our game |
|---|---|---|
| Ground speed before a jump | 135 to 180 km/h; steady riding at 130 to 150 km/h | Cruise 140 km/h |
| Highest speed seen | 216 km/h, near the end of a long drop | Limit 230 km/h |
| Lowest speed, at the top of a jump | 53 to 79 km/h | Result of the physics |
| Time in the air, five large jumps | About 3.3 to 5 s | 3 to 5 s on large jumps |
| Effective gravity, going up | 26 to 39 m/s2 | 29 m/s2 |
| Effective gravity, coming down | 19 to 23 m/s2 | 21 m/s2 |
| Spin rate | About 560 and 750 degrees/s | 650 degrees/s |

Conclusions:
- Gravity is more than twice the real value. Jumps are large because the ramps send
  the rider up steeply at high speed, not because gravity is low.
- In all five jumps, gravity is stronger going up than coming down: a fast rise, then a long fall with
  time for tricks. Use two separate values. Air drag can cause part of this effect.
- Course ramps must be steep. Movement values alone will not give this feel.

Limits: five jumps from one edited promotional clip. Air times are estimated from when
the distance display stops. Speeds are read by eye. Not measured: acceleration, boost, turn rate,
flip rate and crash recovery. Tune those by play.

## 6. Controls and gamepads

Each player selects a layout. **Modern is the default**, because the right stick
is how the players remember the PS3 game.

| Action | Modern (default) | Classic |
|---|---|---|
| Steer | Left stick or D-pad | Left stick or D-pad |
| Crouch, then jump | Hold, then release Cross | Same |
| Spin and flip in the air | Right stick | Left stick or D-pad |
| Boost on the ground | R2 | Square |
| Grab | L1, L2, R1; combinations give other grabs | L1, L2, R1, R2 |
| Tweak the grab | R2 | Square |

One review gives a different PS3 layout: spins on the left stick, grabs on the right stick.
Players can change all buttons in the menu, so either preference works.

**Library: SDL3** (zlib licence). Do not write or fork a DualShock 3 driver.
SDL3 already has one, and its documentation shows it on by default on macOS.
SDL3 also supports DualSense (PS5) controllers.

**Unreal on macOS.** Forum reports describe faults with more than one gamepad.
No result confirms DualShock 3 support. Test in this order, by USB and by Bluetooth:
1. Two DualSense controllers with the built-in Unreal input.
2. One DualShock 3 with the built-in Unreal input.
3. If either test fails, write a small Unreal plugin that reads gamepads through SDL3
   and sends them to Enhanced Input. A commercial SDL3 plugin exists, but its Mac support is not confirmed.

Test in a packaged app, not only in the editor.
Do not use pressure-sensitive buttons or the touchpad for necessary actions.
Vibration is optional.

## 7. Milestones

Races and trick events come first, because the players played these the most. Other modes come later.
Milestone 1 can start with a keyboard while the gamepads are not available.

| # | Build | Exit test |
|---|---|---|
| 0 | Unreal project, packaged Mac app, gamepads, snow test map | DualShock 3 and DualSense each move a box in split screen; 60 fps; memory stays below 16 GB without heavy swap |
| 1 | Grey slope, carve, jump, land, chase camera | You and your dad play for 10 minutes and want to continue |
| 2 | Spins, flips, grabs, boost, crash | You can link jump, trick, boost, jump |
| 3 | One grey race course with rails and side routes | No places where the rider gets stuck |
| 4 | **Race mode:** timer, positions, reset, 4 AI riders. **Trick mode:** score, combos, target scores | A full race and a full trick event finish with correct results |
| 5 | Free ride, menus, saved records | Full session without the editor |
| 6 | Realistic art on one course: snow, light, riders, spray, sound | 60 fps in split screen |
| 7 | More courses and riders at the same quality | All modes work on all courses |

Milestone 1 is the most important. If the movement is not fun on a grey slope,
better art will not correct it.

**Modern additions** (after milestone 5): snow that keeps your tracks, a quick
rewind after a crash, ghost riders, changing weather, photo mode, remappable controls.

## 8. Risks

| Risk | Action |
|---|---|
| Movement does not feel good | Tune at milestone 1 before any art work |
| Scope becomes too large | One course until milestone 7 |
| 16 GB is not sufficient | Measure at milestone 0; use the Godot fallback |
| DualShock 3 or two gamepads do not work | Test at milestone 0; use the SDL3 plugin |
| Add-ons do not support the engine version | Confirm support before you buy |
| Fast rider goes through the terrain | 120 Hz physics and swept ray casts |
| Trick animation takes too long | Blend a few poses in code, not one clip per trick |
| macOS blocks an unsigned app | Build on the Mac that runs it, or use ad-hoc signing |

## 9. Answers and open questions

Known: M4 Mac with 16 GB, SSX (2012) on PS3, USB and Bluetooth gamepads, races
first, placeholder art first, realistic art at the end, Godot and Blender experience.

Also known: M4 MacBook Pro, newest macOS, 50 GB free, Unreal installed,
three DualSense controllers, possibly one DualShock 3.

**Fab budget: $30 in total.** Use it only for an excellent asset or when there is no
free alternative. Buy nothing before milestone 1 passes. Order of priority:
1. Board-riding animation, if Mixamo and our own Blender poses are not good enough.
2. Realistic snow or mountain pack, at milestone 6, if free assets are not good enough.

Open: which Unreal and Xcode versions are installed? `Scripts/mac.sh check` shows them.

## 10. What was not checked

The cloud session could not open most websites or read other GitHub repositories.
Facts here come from search results and repository descriptions. Confirm
emulator compatibility, licences and version support on the official pages.

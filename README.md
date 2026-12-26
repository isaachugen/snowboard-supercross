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
| Grab in the air (see Tricks) | Q, E, F | L1, R1, L2 | L1, R1 or R2, L2 |
| Boost on the snow | Left Shift | R2 | Square |
| Restart the run | R | Triangle | Triangle |
| Change gamepad layout | Tab | Options / Start | Options / Start |
| Camera movement on or off | C | In the debug menu | In the debug menu |
| Debug menu | M | Create / Select | Create / Select |

## Courses

All courses are original. Change the course in the debug menu, or set `StartCourse` in `Config/DefaultGame.ini`.

| Course | Idea |
|---|---|
| Test Slope | Simple slope for feel tests, in a mountain valley |
| Larch Run | Fast forest valley. The creek divides it two times: the creek bed is fast, the high bank has the jumps |
| Blue Hollow | Narrow glacier canyon. The floor is fast. Two ledges climb the walls and end with a long drop |
| Hammer Ridge | High ridge at late sun. Cornices, a rock horn and the largest jumps |
| Lantern Cirque | Four snow bowls, one below the other. Each headwall has three gates: cornice, chute or kicker |

Rails catch the board when you land on them or ride onto the start. Linked tricks make a combo.
The combo is counted after 3.5 s on the snow without a trick, at up to 4 times the points. A crash loses it.
The side of a rail is solid: a slow touch pushes you away, a fast one is a crash.
Long lines work in the same way: old mine railways with curves and high trestles, fallen giant trees, a bus, and the wing of a crashed aeroplane.
The board goes from piece to piece without a stop. Q/E, jumps and rail tricks are the same. The broken end of a railway throws you into the air.
A full boost meter starts a RUSH: 10 s of unlimited boost. Tricks make it longer. Rails and air stop its clock.
Trees, ice and rocks at the sides cause a crash.

### Ice tunnels

Lights and arrows show the mouth of a tunnel. You ride in, carve on the curved walls, and a small ramp at the exit throws you out further down.

| Course | Tunnel | Metres | Way |
|---|---|---|---|
| Larch Run | Root cellar | 1822 to 1930 | Left strand |
| Blue Hollow | Side pipe | 765 to 838 | Left strand |
| Blue Hollow | Middle pipe | 1095 to 1170 | Middle strand |
| Blue Hollow | The blue gate | 1762 to 1834 | All riders, below a wall of ice |
| Hammer Ridge | Tower pipe | 1538 to 1612 | Right strand |
| Hammer Ridge | Wind pipe | 2505 to 2615 | Left strand |
| Lantern Cirque | The first vault | 1155 to 1245 | Right strand |
| Lantern Cirque | The lantern hall | 2214 to 2290 | All riders, below a wall of ice |
| Lantern Cirque | The side vault | 2392 to 2500 | Right strand |

The list is at the top of `Source/SnowboardSupercross/Tunnels.h`, one entry for each tunnel: start, end, strand (or its own path), width and height.
That file cuts the way in, puts the snow on the roof and has the walls that a rider feels. `TunnelMesh.h` makes the look and the light of the caves,
`CourseTunnels.cpp` shows it, and `M_IceCave` adds the pictures. `Tests/TunnelTest.cpp` rides through all of them, `Tests/TunnelLookTest.cpp` examines the meshes.

### Change the mountains

The designs are in `Scripts/terrain/courses.py`. `build.py` puts them on real elevation data (see `assets/CREDITS.md`)
and writes `Source/SnowboardSupercross/CourseData.h`. Python needs numpy, scipy and pillow.

```bash
python3 Scripts/terrain/build.py --cache /tmp/terrain-tiles   # Downloads the tiles the first time
python3 Scripts/terrain/mountains.py --cache /tmp/terrain-tiles   # Far mountains, needs also numba. About 3 minutes for each course
Tests/run.sh                                                  # Can each rider finish? No holes, no traps?
Tests/draw.sh /tmp/pictures                                   # Draws the courses without Unreal (.ppm files)
```

`mountains.py` cuts the far ground with streams, breaks it along hard and soft rock layers, and lets the snow fall, slide and drift.
It writes `MountainData.h` and two pictures for each course (`Art/textures/mountain_*.jpg`). Run it again when the ground beside a course,
the length of a course, or the sun in `CourseSky.cpp` changes. A small change of the ground needs no new run: the game moves the border of the
mountains to it. With a new length, the game shows the older, coarse mountains until you run it.
`python Art/make_crag.py` makes the picture of the layered rock.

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

`Scripts/mac.sh` runs `Scripts/in_unreal.py` in the editor. That runs `make_materials.py`, and then each `make_*_materials.py` and `import_*.py`.
Each script is one group: `make_materials` uses `Art/models` and `Art/textures`, and `import_<name>` uses `Art/<name>`.
Only a group with a changed file runs again. If a group fails, `mac.sh` prints its name, and the next start tries again.
If a model is missing, the game uses simple shapes. To see problems, search the log for `SNOW ART` and `ART IMPORT`.
To import a group again, delete `Content/Generated/Stamps/<group>.txt`.
The models come from code (needs `pip install bpy`): `python Art/make_foliage.py branches surfaces`, then `python Art/make_models.py`, then `python Art/make_foliage.py far`. `python Art/render_sheets.py FOLDER` makes check pictures.

### Mine railways, trunks, wrecks and giant trees

`python Art/make_features.py` makes `Art/features` (the start of the file tells how to get the scans), and `Scripts/import_features.py` imports it to `/Game/Features`.
The places are data at the end of `CourseFeatures.h`: one line for each thing, as X from the start and Y from the centre line.

- `Lines`: long grind lines. A railway is a list of points {X, Y, height above the snow}. Trestles, gate, broken end and solid parts follow from it.
- `Marks`: one large solid thing: a wreck, a cart, a hollow log, a tree.
- `Stands`: a box with giant trees and their distance. The trees keep all routes, ramps, rails and lines free, also after these move.

`FeatureLayout.h` turns this into models, and `CourseFeaturesActor.cpp` shows them. `Tests/features.sh` rides each line and examines each place by the rules in `BadPlace()`: a lane of 12 m on each route, free ramps, landings and ways to a line, and the number of triangles in view.

## Effects and race display

`SnowFx.h` moves the particles and `HudLayout.h` lays out the display. Both are plain C++ and have tests in `Tests/EffectsTest.cpp`.
`Scripts/make_effect_materials.py` makes their materials. An effect without its material is off; the log tells you which.
`Tests/EffectsPreview.cpp` draws test pictures without Unreal. The graffiti font is in `Content/Fonts`, with its licence.

## Music

All music is original. `Art/make_music.py` makes it from formulas, without samples. Each course has its own track.

| Track | Course | Tempo and key | Mood |
|---|---|---|---|
| Timber Bounce | Test Slope, Larch Run | 115.2 BPM, G minor | Funky, with horns and organ |
| Blue Vault | Blue Hollow | 112.5 BPM, C minor | Cool and dusty, with electric piano and vibraphone |
| Stone Breaker | Hammer Ridge | 112.5 BPM, E minor | Hard breakbeat with guitars |
| Lantern Glide | Lantern Cirque | 120 BPM, A minor | Night ride with a bright plucked tune |

A track has four stems of the same length: `base`, `melody`, `energy` and `rush`. They play together, and the game changes their strength.
It also has 35 short sounds: scratches, fills, drum solos, horns and more. They start on the beat.

| The rider | The music |
|---|---|
| Lands a small trick | A short scratch on the next eighth |
| Lands a big trick (500 points or more) | A drum fill, and an answer from horns, organ or guitar, on the next beat |
| Has 3 linked tricks | A long scratch |
| Has 5 linked tricks, or 3 with 4000 points | A drum solo of 2 bars. The stems stop, and are back exactly on the bar |
| Has 8 linked tricks | A drum solo of 4 bars |
| Gets more tricks or more boost | More stems |
| Is in a big air | A thin, dull mix. The landing opens it with a deep hit |
| Grinds a rail | Fast hats and a cut record, until the rail ends |
| Starts a RUSH | All stems |
| Ends a combo of 4 or more | The record runs back, and the calm groove returns |
| Crashes | The record stops. The music starts again on a bar |

These rules are in `MusicMix.h`. `MusicMixer.h` makes the sound, exact to one sample. `MusicPlayer.cpp` gives that sound to Unreal.
In split screen, there is one music. The rider with the best combo leads it.
The debug menu has `Music` and `Music volume`.

`Scripts/import_music.py` turns the Ogg files of `Art/music` into WAV files in `Content/Music` (about 280 MB). It is a group of `Scripts/mac.sh`.
Without these files, the game has no music, and the log has one warning with `MUSIC`.

```bash
python3 -m venv /tmp/music && /tmp/music/bin/pip install numpy scipy numba soundfile
/tmp/music/bin/python Art/make_music.py              # Makes all tracks. About 8 minutes
/tmp/music/bin/python Tools/music_demo.py /tmp/demo  # The music of a simulated ride, one MP3 for each track. Needs ffmpeg
```

`Tests/MusicTest.cpp` examines the rules and the sound engine. When you change the length of a sound, change it also in `MusicMix.h`: the test compares both.

## Rider

The rider is one mesh with 114 bones: jacket, trousers, hood, scarf, gloves, boots, hat, goggles and long hair. `RiderPose.h` moves the body.
`ClothWind.h` moves the hem, hood, hair, scarf, sleeves and trouser legs in the wind. The material adds small ripples with the wave formula of `ClothWind.h`.
If `SK_Rider` is missing, the game shows the rider of separate parts.

```bash
python3 -m venv /tmp/art && /tmp/art/bin/pip install bpy numpy pillow imageio-ffmpeg
/tmp/art/bin/python Art/make_rider.py                      # Sews the clothes, lets them hang on the body, paints, and writes Art/rider
/tmp/art/bin/python Art/render_rider.py /tmp/rider sheet   # Pictures of all poses in the wind, without Unreal
/tmp/art/bin/python Art/render_rider.py /tmp/rider film    # Carve, charge, 540 Indy and landing as MP4
```

`Scripts/make_rider_materials.py` makes the materials and `Scripts/import_rider.py` imports the mesh. Both are groups of `Scripts/mac.sh`. `Tests/run.sh` examines the cloth and the body motion.

## Slope test

Poles: blue = course edge, red = ramp, green = finish.
Hold Space on a ramp and release it near the red poles. Stop the spin before you land.
All feel values are in `Tuning`, at the top of `Source/SnowboardSupercross/RiderSim.h`.

### Tricks

| Grab | Keyboard | Gamepad |
|---|---|---|
| Mute, Indy | Q, E | L1, R1 |
| Nose, Melon | W + Q, S + Q | Stick up + L1, stick down + L1 |
| Stalefish, Tail | W + E, S + E | Stick up + R1, stick down + R1 |
| Method | F, or Q + E | L2, or L1 + R1 |
| Signature trick, only in a RUSH | F with W, S, or A/D | L2 with the stick |

Hold a grab longer for a stronger pose and more points. Let go of a signature trick before you land, or it gives nothing.
On a rail: A/D = boardslide, W = nose press, S = tail press. A rotation onto or off a rail gives extra points.
The same air trick again gives half points until you do three different ones.

**Charge a trick:** hold a spin, flip or grab on the snow for half a second before the jump.
The body twists while it charges. The trick then starts at once with extra speed, both from a
jump and when you ride off an edge. In the Classic layout, hold Cross to charge.

## Controller test (when you have the gamepads)

1. Two PS5 controllers by USB. Each must move only its own box.
2. Two PS5 controllers by Bluetooth.
3. One PS3 controller by USB, then by Bluetooth, together with one PS5 controller.
4. Three PS5 controllers: set `LocalPlayers=3` in `Config/DefaultGame.ini`.

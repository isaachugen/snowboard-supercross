# Preview: the view of the player without Unreal

`scene.py` rides a course with the real movement code, stops at a place, and renders the view of the player with Blender.
Use it to find ugly things before the player does. It is not a replacement for a look in Unreal.

## Start

```
python3 -m venv /tmp/preview && /tmp/preview/bin/pip install bpy numpy pillow   # one time; bpy 5.3 needs Python 3.13
/tmp/preview/bin/python Tools/preview/scene.py --out /tmp/look --course 1 --view start,jump,bend,finish
/tmp/preview/bin/python Tools/preview/swatch.py                                 # snow, shadow and fog colours, in one second
```

| Option | Use |
|---|---|
| `--source DIR` | Folder with `Course.h` and `RiderSim.h`. Uses `CourseMesh.h` and `RiderPose.h` when they exist |
| `--pose DIR` | Folder with `RiderPose.h`, when it is in a different place |
| `--sky FILE` | Another `CourseSky.cpp`, for before and after |
| `--assets DIR ...` | Folders with `.glb` files and a `textures` folder. Also looks in subfolders. A later folder has priority |
| `--view` | `start`, `jump`, `bend`, `finish`, or metres from the start |
| `--snow` | `plain`, `textured` (the material with textures), `proposed` (`proposed.py`), or `auto` |
| `--swap tree_a=fir_01` | Uses one model in the place of another |
| `--place name,metres,side,turn,scale` | Puts one more model on the snow |
| `--exposure`, `--size`, `--samples`, `--threads`, `--tag` | Picture settings |

One picture of 960x540 takes 20 to 90 s with 2 threads. Never commit the pictures.

## Files

- `dump.cpp` compiles with the real course and movement code, and uses `VenueLayout.h` and `NatureLayout.h` for the scenery. It repeats the layout of `SnowField.cpp`, `CourseProps.cpp` and
  the camera of `SnowRiderPawn.cpp`. **Change it when one of these files changes**: it does not read them.
- `top.py` draws the cliffs, rocks, wood, firs and the venue of one course from above: `Tests/nature.sh dump 1 > n.json && python Tools/preview/top.py n.json map.png`.
- `look.py` reads the values of `CourseSky.cpp`, and has the sky, the height fog, bloom and the filmic curve of Unreal.
- `scene.py` builds the scene. `proposed.py` is a proposal for the snow material.

## What is the same as in Unreal, and what is not

Same method: 220 m shadow distance, no shadows from the far mesh, sky light without shadows or bounce light, height fog,
sky with the standard Earth values, bloom size, vignette, contrast, and the filmic curve.

Different, or not confirmed:

- **No value was compared with the engine.** A screenshot of Larch Run (commit 0e8c7f4) showed the same faults:
  sand-coloured snow, dark and sharp far trees, a hard terrain edge behind the finish, pale mountains.
- Exposure: the tool uses +1 step, the standard bias. `CourseSky.cpp` now sets this value, so both should agree.
- Ambient occlusion is ray traced. Unreal uses the screen, so its result is softer and has halos.
- Shadows have exact edges. Unreal's shadow maps are softer, lose small objects far away, and fade out at the end.
- No anti-aliasing noise, no smear, no texture streaming or LOD, no camera shake, no HUD, no snow spray.
- `Noise` of Unreal and `FMath::PerlinNoise2D` have other random tables: the patches are in other places.
- The far air uses one density for the full distance. The small part of the sky light that mirrors is an estimate.
- Models use only colour, roughness, normal and cut-out alpha.

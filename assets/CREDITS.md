# Credits

## Models and textures

All models in `Art/models` are our own. `Art/make_models.py` makes them.

| File | Source | Author | Licence | Date |
|---|---|---|---|---|
| `Art/textures/snow_color.jpg`, `snow_normal.jpg`, `snow_rough.jpg` | Poly Haven "snow_02", 1K: https://polyhaven.com/a/snow_02 | Rob Tuytel | CC0 1.0 | 2026-12-25 |
| `Art/textures/snowscan_floor.jpg` | Poly Haven "snow_floor", 2K: https://polyhaven.com/a/snow_floor | eye-candy.xyz | CC0 1.0 | 2026-12-26 |
| `Art/textures/snowscan_03.jpg` | Poly Haven "snow_03", 2K: https://polyhaven.com/a/snow_03 | Rob Tuytel | CC0 1.0 | 2026-12-26 |
| `Art/textures/rock_color.jpg`, `rock_normal.jpg`, `rock_rough.jpg` | Poly Haven "marble_cliff_03", 1K: https://polyhaven.com/a/marble_cliff_03 | Amal Kumar | CC0 1.0 | 2026-12-25 |

Downloaded files, from `https://dl.polyhaven.org/file/ph-assets/Textures/jpg/1k/`:
`snow_02/snow_02_diff_1k.jpg`, `snow_02/snow_02_nor_dx_1k.jpg`, `snow_02/snow_02_rough_1k.jpg`,
`marble_cliff_03/marble_cliff_03_diff_1k.jpg`, `marble_cliff_03/marble_cliff_03_nor_dx_1k.jpg`, `marble_cliff_03/marble_cliff_03_rough_1k.jpg`.

Changes: `Art/make_textures.py` removed the footprints and the large shapes from the snow, and most of the orange colour from the rock.
Each `snowscan` file has the normal (red, green) and the height (blue) of one scan at 1024 pixels.
`Art/make_foliage.py` makes `snow_pack.jpg`, `snow_ripple.jpg`, `cliff.jpg` and `cliff_normal.jpg` from these pictures, from the CC0 cliff of `mat_rock_cliff` (Poly Haven "marble_cliff_01", see the list of scans below) and from our own patterns. The tree, ice, cloth and snow cloud (`snow_puff.jpg`) pictures are completely our own.
Poly Haven publishes all its assets as CC0. The licence page itself was not reachable from the cloud session, so it was not read there.

Pose reference only (no file or picture is in this repository): The Camp of Champions Snowboard & Ski Summer Camp, Flickr, CC BY 2.0.

### Mine railways, trunks, wrecks and giant trees

All models in `Art/features` are our own, and so are the vehicles, the names on them and the graffiti: `Art/make_features.py` makes them.
Its shared surfaces in `materials.glb` use these scans (2K, colours changed). The timber, paint, steel and glass are painted by the script.
The branches of the giant trees come from the picture of the firs in `Art/scans` (see the list of scans).

| Scan | Use | Author | Licence | Date |
|---|---|---|---|---|
| https://polyhaven.com/a/pine_bark | bark of the grey giants, trunks and logs | Dimitrios Savva | CC0 1.0 | 2026-12-26 |
| https://polyhaven.com/a/metasequoia_bark | bark of the red giants | Charlotte Baglioni | CC0 1.0 | 2026-12-26 |
| https://polyhaven.com/a/rust_coarse_01 | rust | Dimitrios Savva, Rico Cilliers | CC0 1.0 | 2026-12-26 |
| https://polyhaven.com/a/rusty_metal_04 | old sheet metal | Amal Kumar | CC0 1.0 | 2026-12-26 |
| https://polyhaven.com/a/snow_02 | snow on the models | Rob Tuytel | CC0 1.0 | 2026-12-26 |
| https://polyhaven.com/a/rock_08 | stones and earth | Rob Tuytel | CC0 1.0 | 2026-12-26 |

## Terrain

The shape of the mountains in `Source/SnowboardSupercross/CourseData.h` comes from real elevation data, changed by
`Scripts/terrain/build.py`. The real places were chosen only for their form. The courses are our own designs.

- Source: Terrain Tiles (Mapzen / Tilezen "Joerd"), open data on AWS, zoom 12 and 14:
  `https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{z}/{x}/{y}.png`
- Downloaded: 2026-12-25
- `Scripts/terrain/mountains.py` uses the same tiles (zoom 12, a larger area) for `MountainData.h` and `Art/textures/mountain_*.jpg`.
  Erosion, rock layers, snow and ice are our own calculation. `crag.jpg` and `crag_normal.jpg` are completely our own (`Art/make_crag.py`).
- Attribution text: https://github.com/tilezen/joerd/blob/master/docs/attribution.md

| Course | Real ground | Latitude, longitude |
|---|---|---|
| Test Slope (surroundings) | San Juan Mountains, Colorado, USA | 37.87919, -107.82257, mirrored |
| Larch Run | East Tyrol, Austria | 46.87873, 12.40356 |
| Blue Hollow | Lienz area, Austria | 46.75421, 12.83100 |
| Hammer Ridge | San Juan Mountains, Colorado, USA | 37.66426, -107.62207 |
| Lantern Cirque | San Juan Mountains, Colorado, USA | 37.87919, -107.82257 |

Required text (keep it if you share the game):

- Mapzen
- Austria terrain data © offene Daten Österreichs – Digitales Geländemodell (DGM) Österreich
- Europe terrain data produced using Copernicus data and information funded by the European Union - EU-DEM layers
- United States 3DEP (formerly NED) and global GMTED2010 and SRTM terrain data courtesy of the U.S. Geological Survey

## Font

| File | Author | Licence | Source | Date |
|---|---|---|---|---|
| PermanentMarker-Regular.ttf | Font Diner, Inc. (2010) | Apache 2.0, see PermanentMarker-LICENSE.txt | https://fonts.google.com/specimen/Permanent+Marker | 2026-12-25 |

## Scanned models and materials

Files: `Art/scans/<name>.glb` (and `<name>_far.glb`). All sources are from Poly Haven, licence CC0 1.0
(https://polyhaven.com/license). Downloaded: 2026-12-25. Credit is not required, but we give it.
Changes: fewer triangles, new baked textures, greyer rock and added snow. The firs are new trees made from scanned
branches. `mat_snow_packed` has our own groomed ridges, and `mat_ice` is a marble scan with new colours.

| Asset | Source | Author | Licence |
|---|---|---|---|
| barrel_wood | https://polyhaven.com/a/wine_barrel_01, https://polyhaven.com/a/snow_02 | James Ray Cock; Rob Tuytel | CC0 1.0 |
| bench_log | https://polyhaven.com/a/wood_planks_grey, https://polyhaven.com/a/pine_bark, https://polyhaven.com/a/snow_02 | Rob Tuytel; Dimitrios Savva | CC0 1.0 |
| cabin | https://polyhaven.com/a/wood_planks_grey, https://polyhaven.com/a/weathered_planks, https://polyhaven.com/a/pine_bark, https://polyhaven.com/a/marble_cliff_01, https://polyhaven.com/a/snow_02 | Rob Tuytel; Dario Barresi, Dimitrios Savva; Dimitrios Savva; Amal Kumar | CC0 1.0 |
| cliff_blocks | https://polyhaven.com/a/namaqualand_cliff_01 | Jenelle van Heerden, Rico Cilliers | CC0 1.0 |
| cliff_ledge | https://polyhaven.com/a/rock_face_01 | Dario Barresi | CC0 1.0 |
| cliff_long | https://polyhaven.com/a/coastal_cliff_02 | Rob Tuytel | CC0 1.0 |
| cliff_tower | https://polyhaven.com/a/mountainside | Dario Barresi, Rico Cilliers | CC0 1.0 |
| cliff_wall | https://polyhaven.com/a/namaqualand_cliff_02 | Dario Barresi, Rico Cilliers | CC0 1.0 |
| crate_wood | https://polyhaven.com/a/wooden_crate_01, https://polyhaven.com/a/snow_02 | James Ray Cock; Rob Tuytel | CC0 1.0 |
| fence_rail | https://polyhaven.com/a/wood_planks_grey, https://polyhaven.com/a/pine_bark, https://polyhaven.com/a/snow_02 | Rob Tuytel; Dimitrios Savva | CC0 1.0 |
| fence_snow | https://polyhaven.com/a/wood_planks_grey, https://polyhaven.com/a/snow_02 | Rob Tuytel | CC0 1.0 |
| fir_mid | https://polyhaven.com/a/fir_sapling_medium, https://polyhaven.com/a/pine_bark | Rob Tuytel, Rico Cilliers; Dimitrios Savva | CC0 1.0 |
| fir_tall | https://polyhaven.com/a/fir_sapling_medium, https://polyhaven.com/a/pine_bark | Rob Tuytel, Rico Cilliers; Dimitrios Savva | CC0 1.0 |
| fir_young | https://polyhaven.com/a/fir_sapling_medium, https://polyhaven.com/a/pine_bark | Rob Tuytel, Rico Cilliers; Dimitrios Savva | CC0 1.0 |
| lamp_post | https://polyhaven.com/a/street_lamp_01 | Josh Dean | CC0 1.0 |
| lantern_wood | https://polyhaven.com/a/wooden_lantern_01 | James Ray Cock | CC0 1.0 |
| log_fallen | https://polyhaven.com/a/dead_tree_trunk_02 | Jenelle van Heerden, Rico Cilliers | CC0 1.0 |
| log_pile | https://polyhaven.com/a/weathered_planks, https://polyhaven.com/a/pine_bark, https://polyhaven.com/a/snow_02 | Dario Barresi, Dimitrios Savva; Dimitrios Savva; Rob Tuytel | CC0 1.0 |
| log_straight | https://polyhaven.com/a/dead_tree_trunk | Rob Tuytel | CC0 1.0 |
| mat_fabric_tech | https://polyhaven.com/a/scuba_suede | colormass, Rico Cilliers | CC0 1.0 |
| mat_ice | https://polyhaven.com/a/marble_cliff_05 | Amal Kumar | CC0 1.0 |
| mat_metal_plate | https://polyhaven.com/a/blue_metal_plate | Rob Tuytel | CC0 1.0 |
| mat_metal_roof | https://polyhaven.com/a/box_profile_metal_sheet | Amal Kumar | CC0 1.0 |
| mat_rock_cliff | https://polyhaven.com/a/marble_cliff_01 | Amal Kumar | CC0 1.0 |
| mat_rock_grey | https://polyhaven.com/a/marble_cliff_05 | Amal Kumar | CC0 1.0 |
| mat_snow_clean | https://polyhaven.com/a/snow_02 | Rob Tuytel | CC0 1.0 |
| mat_snow_packed | https://polyhaven.com/a/snow_02 | Rob Tuytel | CC0 1.0 |
| mat_wood_planks | https://polyhaven.com/a/weathered_planks | Dario Barresi, Dimitrios Savva | CC0 1.0 |
| picnic_table | https://polyhaven.com/a/wooden_picnic_table, https://polyhaven.com/a/snow_02 | Ulan Cabanilla; Rob Tuytel | CC0 1.0 |
| rock_block | https://polyhaven.com/a/namaqualand_boulder_03 | Jenelle van Heerden, Dario Barresi | CC0 1.0 |
| rock_boulder_a | https://polyhaven.com/a/boulder_01 | Rico Cilliers | CC0 1.0 |
| rock_cluster | https://polyhaven.com/a/namaqualand_boulder_02 | Greg Zaal, Rico Cilliers | CC0 1.0 |
| rock_dome | https://polyhaven.com/a/namaqualand_boulder_04 | Jenelle van Heerden | CC0 1.0 |
| rock_mossy_b | https://polyhaven.com/a/rock_moss_set_01 | Kless Gyzen | CC0 1.0 |
| rock_shard | https://polyhaven.com/a/namaqualand_boulder_06 | Greg Zaal, Jenelle van Heerden | CC0 1.0 |
| rock_slab | https://polyhaven.com/a/namaqualand_boulder_05 | Jenelle van Heerden, Dario Barresi | CC0 1.0 |
| stump_a | https://polyhaven.com/a/tree_stump_01 | Rob Tuytel | CC0 1.0 |
| trail_sign | https://polyhaven.com/a/wood_planks_grey, https://polyhaven.com/a/pine_bark, https://polyhaven.com/a/snow_02 | Rob Tuytel; Dimitrios Savva | CC0 1.0 |

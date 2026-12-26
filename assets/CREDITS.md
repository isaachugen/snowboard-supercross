# Credits

## Models and textures

All models in `Art/models` are our own. `Art/make_models.py` makes them.

| File | Source | Author | Licence | Date |
|---|---|---|---|---|
| `Art/textures/snow_color.jpg`, `snow_normal.jpg`, `snow_rough.jpg` | Poly Haven "snow_02", 1K: https://polyhaven.com/a/snow_02 | Rob Tuytel | CC0 1.0 | 2026-12-25 |
| `Art/textures/rock_color.jpg`, `rock_normal.jpg`, `rock_rough.jpg` | Poly Haven "marble_cliff_03", 1K: https://polyhaven.com/a/marble_cliff_03 | Amal Kumar | CC0 1.0 | 2026-12-25 |

Downloaded files, from `https://dl.polyhaven.org/file/ph-assets/Textures/jpg/1k/`:
`snow_02/snow_02_diff_1k.jpg`, `snow_02/snow_02_nor_dx_1k.jpg`, `snow_02/snow_02_rough_1k.jpg`,
`marble_cliff_03/marble_cliff_03_diff_1k.jpg`, `marble_cliff_03/marble_cliff_03_nor_dx_1k.jpg`, `marble_cliff_03/marble_cliff_03_rough_1k.jpg`.

Changes: `Art/make_textures.py` removed the footprints and the large shapes from the snow, and most of the orange colour from the rock.
Poly Haven publishes all its assets as CC0. The licence page itself was not reachable from the cloud session, so it was not read there.

Pose reference only (no file or picture is in this repository): The Camp of Champions Snowboard & Ski Summer Camp, Flickr, CC BY 2.0.

## Terrain

The shape of the mountains in `Source/SnowboardSupercross/CourseData.h` comes from real elevation data, changed by
`Scripts/terrain/build.py`. The real places were chosen only for their form. The courses are our own designs.

- Source: Terrain Tiles (Mapzen / Tilezen "Joerd"), open data on AWS, zoom 12 and 14:
  `https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{z}/{x}/{y}.png`
- Downloaded: 2026-12-25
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

"""The design of each mountain course. build.py turns this into Source/SnowboardSupercross/CourseData.h.

All distances are game metres. `x` goes downhill. `off` is the distance to the right of the centre line.

place    Real ground that gives the shape: latitude, longitude, azimuth. Chosen only for its form.
begin    Real metres from the place to the start. Default 0.
mirror   True: left and right of the real ground change places.
bank     Only for the Test Slope: the course is a plane with sides that rise as bank * (distance from edge)^2.
shrink   Real metres for one game metre. tall: height scale.
form     'valley' follows the lowest line of the real ground, 'ridge' the highest line.
grade    Steepness along the centre line: (x, grade).
floor    Half width of the rideable floor: (x, left, right).
cloud_sea  Height of a sea of cloud. OpenValley() in Course.h opens the mountains around it. Default: none.
ramps    x, off, length, height, half width. The lip is at x + length. Whole metres only.
rails    x0, off0, x1, off1.
groves   Scenery between two routes: x0, x1, off, half width.

Features. `path` is (x, off) points. Each feature starts and ends softly.
gully    A channel with raised banks.      spine   A crest that divides two routes.
ledge    A flat shelf in a side wall. `lift` is (x, height above the floor).
step     A headwall across the course.     mound   A natural bump to jump from.

routes   Names and (x, off) points of the lines that a rider can choose. Tests and pictures use them.
"""

COURSES = [
    dict(
        name="Test Slope",
        idea="A simple slope for feel tests. The rideable part is a formula (see `bank`), only the surroundings are real ground.",
        place=(37.87919, -107.82257, 20), begin=350, mirror=True, bank=0.012, shrink=1.0, tall=1.0, form="valley",
        finish=2400, follow=0.0, seed=71,
        props="None", density=0, tint=(0.95, 0.98, 1.0), edge=45,
        grade=[(0, .42), (2400, .42)],
        floor=[(0, 45, 45), (2400, 45, 45), (2650, 66, 66), (3000, 70, 70)],
        wall=dict(gain=1.0, least=0.012, most=1.2), rough=1.0,
        ramps=[(260, 0, 35, 17, 11), (610, -20, 35, 17, 11), (960, 18, 35, 17, 11), (1310, 0, 35, 17, 11), (1660, 24, 35, 17, 11), (2010, 0, 35, 17, 11)],
        rails=[(400, 12, 460, 12), (760, 16, 820, 12), (1500, -10, 1570, -10)],
        groves=[], features=[], routes=[("Main line", [(0, 0), (2400, 0)])]),
    dict(
        name="Larch Run",
        idea="A fast forest valley. The creek divides it two times: the creek bed is smooth and fast, the bank has jumps.",
        place=(46.87873, 12.40356, 0), shrink=1.20, tall=1.0, form="valley",
        finish=3050, follow=0.75, seed=11,
        props="Trees", density=0.62, tint=(0.98, 0.98, 0.97), edge=45,
        grade=[(0, .46), (250, .43), (560, .40), (1050, .42), (1250, .36), (1650, .45), (2100, .39), (2350, .43), (2700, .40), (2910, .39), (3050, .17)],
        floor=[(0, 50, 50), (300, 42, 46), (560, 52, 50), (1000, 50, 52), (1250, 32, 40), (1450, 42, 30), (1750, 50, 50), (2230, 50, 52),
               (2400, 40, 40), (2650, 46, 30), (2850, 40, 46), (3000, 64, 64), (3700, 70, 70)],
        wall=dict(gain=1.0, least=0.0065, most=1.15), rough=1.0,
        ramps=[(290, 0, 34, 13, 12), (650, 12, 32, 13, 9), (870, 14, 34, 14, 9), (1180, -6, 36, 13, 12), (1490, 10, 34, 13, 11),
               (1840, 38, 32, 14, 8), (2090, 39, 34, 13, 8), (2400, 0, 38, 14, 14), (2740, -14, 32, 10, 10)],
        rails=[(735, -37, 810, -35), (1960, 40, 2030, 38), (2600, 12, 2670, 14)],
        groves=[(600, 990, -18, 2.5), (1790, 2200, 18, 2.5)],
        features=[
            dict(kind="spine", path=[(560, -16), (700, -18), (850, -19), (1020, -16)], width=8, height=8),
            dict(kind="gully", path=[(520, -20), (640, -35), (740, -37), (820, -35), (920, -41), (1060, -18)], width=11, depth=5),
            dict(kind="spine", path=[(1750, 16), (1900, 19), (2050, 17), (2230, 18)], width=8, height=9),
            dict(kind="gully", path=[(1690, 0), (1800, -8), (2000, -12), (2200, -8), (2330, 0)], width=13, depth=6),
            dict(kind="mound", x=1330, off=28, length=26, width=9, height=3.2),
            dict(kind="mound", x=1400, off=-24, length=26, width=9, height=3.2),
            dict(kind="mound", x=2620, off=-30, length=28, width=9, height=3.5),
            dict(kind="gully", path=[(1230, 0), (1330, -8), (1430, 6), (1560, 0)], width=12, depth=2.5),
        ],
        routes=[
            ("Main line", [(0, 0), (650, 12), (904, 14), (1180, -6), (1490, 10), (1700, 0), (1850, -9), (2200, -9), (2400, 0), (2740, -4), (3050, 0)]),
            ("Creek: speed and one log", [(420, 0), (560, -28), (640, -35), (735, -37), (810, -35), (920, -41), (1060, -16), (1180, -6)]),
            ("High bank: two jumps and a rail", [(1640, 8), (1750, 34), (1840, 38), (1960, 40), (2090, 39), (2280, 24), (2400, 0)]),
            ("Last bend: log or side jump", [(2438, 0), (2600, 12), (2670, 14), (2740, -14), (2900, 0)]),
        ]),
    dict(
        name="Blue Hollow",
        idea="A narrow glacier canyon. The floor is the fast line. Two ledges climb the walls and end high above it.",
        place=(46.75421, 12.83100, 40), shrink=1.32, tall=0.92, form="valley",
        finish=2900, follow=0.8, seed=23,
        props="IceSpires", density=0.34, tint=(0.88, 0.95, 1.0), edge=22,
        grade=[(0, .44), (300, .42), (700, .38), (1150, .44), (1500, .40), (2000, .42), (2350, .44), (2760, .42), (2900, .17)],
        floor=[(0, 34, 34), (250, 24, 24), (520, 20, 20), (900, 17, 24), (1250, 22, 20), (1420, 26, 26), (1750, 22, 16), (2100, 20, 20),
               (2320, 26, 26), (2620, 22, 22), (2810, 68, 68), (3550, 72, 72)],
        wall=dict(gain=1.0, least=0.017, most=1.45), rough=0.8,
        ramps=[(300, 0, 32, 13, 9), (560, 0, 24, 5, 20), (905, 8, 32, 11, 7), (1210, -43, 28, 10, 7), (1400, 0, 24, 6, 22),
               (1690, -7, 34, 12, 8), (2050, 42, 28, 10, 7), (2260, 0, 26, 7, 22), (2590, 0, 36, 18, 10)],
        rails=[(1125, 13, 1190, 12), (1885, 11, 1950, 12)],
        groves=[(800, 1080, -23, 3), (1740, 1960, 23, 3)],
        features=[
            dict(kind="step", x=586, length=60, height=15),
            dict(kind="step", x=1426, length=65, height=20),
            dict(kind="step", x=2288, length=65, height=20),
            dict(kind="ledge", path=[(690, -20), (820, -36), (1000, -43), (1240, -43)], width=10, lift=[(690, 1), (850, 11), (1240, 14)]),
            dict(kind="ledge", path=[(1540, 20), (1680, 36), (1860, 42), (2080, 42)], width=10, lift=[(1540, 1), (1700, 11), (2080, 14)]),
            dict(kind="mound", x=760, off=20, length=24, width=7, height=2.6),
            dict(kind="mound", x=2170, off=-18, length=24, width=7, height=2.6),
            dict(kind="mound", x=2480, off=19, length=24, width=7, height=2.6),
        ],
        routes=[
            ("Canyon floor: speed", [(0, 0), (500, 0), (700, 6), (850, -4), (1240, 0), (1660, 6), (1760, -2), (2300, 0), (2480, 2), (2900, 0)]),
            ("Left ledge: height, then a long drop", [(620, -12), (700, -22), (820, -36), (1000, -43), (1210, -43), (1330, -34), (1424, -14)]),
            ("Right ledge: height, then a long drop", [(1480, 12), (1560, 22), (1680, 36), (1860, 42), (2050, 42), (2170, 34), (2280, 12)]),
            ("Low jumps and rails", [(700, 6), (905, 8), (1020, 11), (1125, 13), (1190, 12), (1400, 0), (1600, -6), (1690, -7), (1800, 4), (1885, 11), (1950, 12), (2100, 4)]),
        ]),
    dict(
        name="Hammer Ridge",
        idea="The crest of a high ridge with open air on both sides. Cornice drops, a rock horn, and the largest jumps.",
        place=(37.66426, -107.62207, 280), begin=380, shrink=1.10, tall=1.36, form="ridge",
        finish=3400, follow=0.8, seed=37,
        props="Rocks", density=0.42, tint=(0.98, 0.97, 0.97), edge=50, cloud_sea=-1760,
        grade=[(0, .46), (400, .42), (1000, .44), (1250, .40), (1700, .42), (2150, .44), (2600, .40), (3000, .46), (3250, .43), (3400, .17)],
        floor=[(0, 60, 60), (500, 56, 60), (1200, 60, 60), (1700, 62, 60), (2000, 52, 52), (2300, 58, 60), (2800, 60, 58), (3350, 66, 66), (4000, 70, 70)],
        wall=dict(gain=1.0, least=0.0, most=1.3), rough=1.3,
        ramps=[(240, 0, 38, 17, 13), (520, 0, 26, 6, 34), (800, -24, 34, 10, 10), (800, 26, 34, 9, 10), (1070, 0, 28, 7, 36),
               (1370, 14, 34, 12, 10), (1590, 16, 34, 12, 10), (1900, 0, 28, 7, 34), (2170, 0, 40, 16, 15), (2520, 38, 36, 11, 9),
               (2760, 36, 26, 7, 12), (3050, 0, 42, 20, 15)],
        rails=[(955, -42, 1030, -40), (2655, 45, 2725, 45)],
        groves=[(1290, 1700, -21, 2), (2480, 2780, 18, 1.5)],
        features=[
            dict(kind="step", x=548, length=65, height=24),
            dict(kind="step", x=1100, length=70, height=28),
            dict(kind="step", x=1930, length=70, height=30),
            dict(kind="step", x=2820, length=80, height=22),
            dict(kind="spine", path=[(1240, -17), (1400, -18), (1550, -19), (1730, -17)], width=10, height=13),
            dict(kind="gully", path=[(1200, -22), (1330, -40), (1500, -42), (1650, -40), (1800, -14)], width=13, depth=9),
            dict(kind="spine", path=[(2440, 17), (2620, 19), (2800, 17)], width=8, height=8),
            dict(kind="gully", path=[(2380, 0), (2500, -8), (2640, -14), (2760, -10), (2900, 0)], width=15, depth=7),
            dict(kind="mound", x=1480, off=-50, length=30, width=9, height=3.6),
            dict(kind="mound", x=2690, off=-34, length=28, width=9, height=3.4),
        ],
        routes=[
            ("Crest: cornices and the largest jumps", [(0, 0), (520, 0), (720, 10), (800, 26), (950, 20), (1070, 0), (1250, 10), (1370, 14), (1624, 16), (1900, 0),
                                                       (2210, 0), (2400, 0), (2640, -13), (2820, -8), (3050, 0), (3400, 0)]),
            ("Wind scoop: speed below the horn", [(1130, -6), (1230, -28), (1330, -40), (1500, -42), (1650, -40), (1800, -14), (1900, 0)]),
            ("High shelf: jump, rail and small cornice", [(2330, 10), (2440, 34), (2520, 38), (2600, 42), (2655, 45), (2725, 45), (2760, 40), (2900, 22), (3050, 0)]),
            ("Left kicker and edge rail", [(600, -8), (720, -22), (800, -24), (880, -34), (955, -42), (1030, -40), (1098, -20), (1200, -4)]),
        ]),
    dict(
        name="Lantern Cirque",
        idea="A stair of four wide snow bowls at dusk. Each bowl is a rest, and ends at a headwall with three gates.",
        place=(37.87919, -107.82257, 20), shrink=1.15, tall=1.1, form="valley",
        finish=3250, follow=0.5, seed=53,
        props="Rocks", density=0.30, tint=(0.95, 0.95, 1.0), edge=52,
        grade=[(0, .46), (260, .36), (480, .30), (640, .42), (960, .30), (1230, .30), (1400, .42), (1700, .30), (1950, .31), (2120, .42),
               (2420, .30), (2680, .32), (2850, .44), (3100, .42), (3250, .17)],
        floor=[(0, 44, 44), (300, 58, 60), (560, 46, 46), (700, 40, 40), (1000, 62, 60), (1280, 50, 50), (1420, 38, 42), (1700, 60, 64),
               (2000, 50, 50), (2150, 40, 38), (2420, 62, 62), (2720, 50, 50), (2900, 42, 42), (3200, 66, 66), (3900, 70, 70)],
        wall=dict(gain=1.0, least=0.008, most=1.2), rough=1.0,
        ramps=[(545, 8, 26, 6, 18), (545, 48, 26, 9, 6), (850, 0, 34, 14, 11), (1245, -22, 28, 7, 20), (1245, 24, 34, 13, 9), (1560, -6, 34, 13, 11),
               (1965, 20, 28, 7, 22), (1965, -24, 34, 14, 9), (2290, 8, 34, 12, 11), (2690, 0, 40, 13, 16), (2950, -20, 32, 12, 10)],
        rails=[(1110, 34, 1185, 30), (2520, -26, 2600, -22)],
        groves=[],
        features=[
            dict(kind="step", x=573, length=70, height=26),
            dict(kind="step", x=1275, length=70, height=30),
            dict(kind="step", x=1995, length=70, height=32),
            dict(kind="step", x=2732, length=80, height=34),
            dict(kind="gully", path=[(440, -18), (560, -36), (680, -36), (800, -12)], width=11, depth=8),
            dict(kind="gully", path=[(1140, 14), (1240, 5), (1360, 2), (1500, 2)], width=8, depth=6),
            dict(kind="gully", path=[(1860, 32), (1980, 50), (2100, 46), (2230, 16)], width=11, depth=8),
            dict(kind="gully", path=[(2600, -20), (2710, -38), (2830, -36), (2960, -10)], width=11, depth=8),
            dict(kind="mound", x=370, off=-34, length=30, width=11, height=3.4),
            dict(kind="mound", x=370, off=34, length=30, width=11, height=3.4),
            dict(kind="mound", x=1090, off=-36, length=30, width=11, height=3.6),
            dict(kind="mound", x=1800, off=36, length=30, width=11, height=3.6),
            dict(kind="mound", x=1790, off=-38, length=30, width=11, height=3.6),
            dict(kind="mound", x=2500, off=36, length=30, width=11, height=3.8),
        ],
        routes=[
            ("Middle gates: cornice after cornice", [(0, 0), (450, 6), (571, 8), (850, 0), (1140, -14), (1273, -22), (1560, -6), (1860, 14), (1993, 20), (2290, 8), (2560, 0),
                                                     (2730, 0), (2950, 0), (3250, 0)]),
            ("Chutes: speed, no jump", [(300, 0), (440, -18), (560, -36), (680, -36), (800, -14), (1000, 10), (1140, 12), (1240, 5), (1360, 2), (1500, 18), (1700, 28), (1860, 34),
                                        (1980, 50), (2100, 46), (2230, 24), (2400, -4), (2600, -20), (2710, -38), (2830, -36), (2960, -10)]),
            ("Kickers: the most air", [(300, 10), (450, 44), (571, 48), (700, 24), (850, 0), (1110, 34), (1185, 30), (1245, 24), (1400, 8), (1560, -6), (1800, -20), (1965, -24),
                                       (2150, -6), (2290, 8), (2520, -26), (2600, -22), (2690, -4), (2820, -12), (2950, -20), (3120, -8)]),
        ]),
]

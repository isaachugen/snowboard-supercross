"""Prints the colour of flat snow for each course, in one second and without Blender. Use it to set the table in CourseSky.cpp.

    python swatch.py [CourseSky.cpp]
"""
import os
import sys

import numpy as np

import look as Look

HERE = os.path.dirname(os.path.abspath(__file__))
PATH = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "../../Source/SnowboardSupercross/CourseSky.cpp")
# Name, average steepness, snow tint: from Course.h. The snow colours have an average brightness of 0.8 x 0.93.
COURSES = [("Test Slope", 0.42, (0.95, 0.98, 1.0)), ("Larch Run", 0.43, (0.98, 0.98, 0.97)), ("Blue Hollow", 0.43, (0.88, 0.95, 1.0)),
           ("Hammer Ridge", 0.45, (0.98, 0.97, 0.97)), ("Lantern Cirque", 0.38, (0.95, 0.95, 1.0))]


def show(light, sky):
    flat = dict(sky, Bloom=0, Vignette=0)
    return tuple(int(round(v * 255)) for v in Look.develop(np.array(light)[None, None], flat)[0, 0])


dirs, _ = Look.sphere(128)
print("Screen colour, 0 to 255: snow in the sun, the same with neutral snow, snow in shadow, sky in front (10 degrees up), fog")
for index, (name, grade, tint) in enumerate(COURSES):
    sky = Look.read_sky(PATH, index)
    up, yaw = np.radians(sky["SunHeight"]), np.radians(sky["SunFrom"])
    sun = np.array([np.cos(up) * np.cos(yaw), np.cos(up) * np.sin(yaw), np.sin(up)])
    air = Look.Sky(sun, sky["Dust"])
    lux = sky["SunPower"] * sky["SunColor"]
    panorama = air.march(Look.GROUND + sky["PlanetTop"] / 1000 - 0.5, dirs)[0] * lux
    normal = np.array([grade, 0, 1]) / np.hypot(grade, 1)
    ambient = Look.around(panorama, normal[None])[0] * sky["SkyPower"] * sky["SkyTint"]
    direct = lux * air.through(np.array(Look.GROUND), np.array(sun[2])) * max(0, normal @ sun) / np.pi
    snow = 0.8 * 0.93 * np.array(tint)
    front = Look.read_panorama(panorama, np.array([[np.cos(0.175), 0, np.sin(0.175)]]))[0]
    print(f"{name:15}", show(snow * (direct + ambient), sky), show(0.744 * (direct + ambient), sky), show(snow * ambient, sky), show(front, sky), show(sky["FogColor"], sky),
          "| light", np.round(direct, 2), "sky light", np.round(ambient, 3))

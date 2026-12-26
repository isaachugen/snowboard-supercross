"""A proposal for the rock in M_Snow (Scripts/make_materials.py). Try it with: scene.py --snow proposed

M_Snow repeats one rock picture each 9 m, so a high wall looks knitted. Here a second read of the same picture, 71 m wide,
breaks the repeat, and the colour is darker and bluer. In Unreal: one more two_walls(), one multiply, another ROCK_TINT.
"""
from scene import far_mean, load, snow_textured, two_walls

MEAN = (0.17, 0.155, 0.155)  # Of rock_color.jpg, linear.


def rock(s, textures):
    image = load(textures["rock_color"], False)
    small = far_mean(s, two_walls(s, image, 9.0), MEAN, 9.0)
    large = far_mean(s, two_walls(s, image, 71.0), MEAN, 71.0)
    # small x large x 4.6 = the mean brightness x 0.75. The large picture also moves the edge of the snow.
    return s.mix(small, large, 0.6), s.vec("MULTIPLY", s.vec("MULTIPLY", small, large), (3.6, 4.4, 5.0))


def snow(textures):
    return snow_textured(textures, rock)

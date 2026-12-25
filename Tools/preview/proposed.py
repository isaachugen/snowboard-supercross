"""A proposal for M_Snow in Scripts/make_materials.py. Try it with: scene.py --snow proposed

Each constant here is a constant of the Unreal material. Unreal has no cost for the maths, but each picture() is one
texture read: 8 in total, with the 3 textures that M_Snow already uses and 2 of M_Rock.
"""
from scene import bent, load


def snow(textures):
    need = ("snow_color", "snow_normal", "snow_rough", "rock_color")
    missing = [n for n in need if n not in textures]
    if missing:
        raise SystemExit(f"--snow proposed needs the textures {missing} in an asset folder")

    def build(s):
        place = s.node("NewGeometry")
        at = place.outputs["Position"]
        x, y, z = s.split(at)
        distance = s.node("CameraData").outputs["View Distance"]
        vertex = s.node("VertexColor", layer_name="Color")
        flat = s.join(x, y, 0.0)

        # 1. Three sizes of shape: grain (3 m), lumps (14 m, turned by 37 degrees) and wind lines (26 x 7 m).
        near = s.vec("SCALE", flat, 1 / 3.0)
        turned = s.join(s.math("ADD", s.math("MULTIPLY", x, 0.0570), s.math("MULTIPLY", y, 0.0430)),
                        s.math("SUBTRACT", s.math("MULTIPLY", y, 0.0570), s.math("MULTIPLY", x, 0.0430)), 0.0)
        wind = s.join(s.math("MULTIPLY", x, 1 / 26.0), s.math("MULTIPLY", y, 1 / 7.0), 0.0)
        fade = s.lerp(1.0, 0.2, s.step(distance, 15.0, 90.0))  # The grain fades, so that it does not flicker or repeat.
        slope = [0.0, 0.0]
        for uv, strength in ((near, s.math("MULTIPLY", fade, 1.3)), (turned, 1.5), (wind, 1.1)):
            n = s.split(s.picture(load(textures["snow_normal"], True), uv))
            slope = [s.math("ADD", slope[k], s.math("MULTIPLY", s.math("SUBTRACT", n[k], 0.5), strength)) for k in (0, 1)]

        # 2. Colour: low contrast close to the camera, large soft patches far away. Blue in the hollows, white on the crests.
        fine = s.split(s.picture(load(textures["snow_color"], False), near))[0]
        wide = s.split(s.picture(load(textures["snow_color"], False), turned))[0]
        bright = s.lerp(0.86, 1.12, s.math("MULTIPLY", fine, wide))
        patch = s.step(s.noise(at, 45.0, 1.0), 0.35, 0.65)
        tint = s.mix((0.88, 0.94, 1.02), (1.04, 1.03, 1.01), patch)
        white = s.vec("MULTIPLY", s.vec("SCALE", vertex.outputs[0], bright), tint)

        # 3. Rock from the alpha of the vertex colour. The steep part uses the height, so the picture does not stretch.
        side = s.math("ADD", x, s.math("MULTIPLY", y, 0.8))
        small = s.picture(load(textures["rock_color"], False), s.join(s.math("MULTIPLY", side, 1 / 11.0), s.math("MULTIPLY", z, 1 / 11.0), 0.0))
        large = s.picture(load(textures["rock_color"], False), s.join(s.math("MULTIPLY", side, 1 / 83.0), s.math("MULTIPLY", z, 1 / 83.0), 0.0))
        stone = s.vec("MULTIPLY", s.vec("MULTIPLY", small, large), (1.6, 1.75, 1.95))
        edge = s.math("ADD", vertex.outputs["Alpha"], s.math("MULTIPLY", s.math("SUBTRACT", wide, 0.6), 0.9))
        rock = s.step(edge, 0.35, 0.65)

        rough = s.lerp(0.55, 0.85, s.split(s.picture(load(textures["snow_rough"], True), near))[0])
        return dict(color=s.mix(white, stone, rock), rough=s.lerp(rough, 0.9, rock), specular=0.35, normal=bent(s, slope[0], slope[1]))

    return build

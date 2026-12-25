"""Makes the snow and ice materials. Scripts/mac.sh runs this in the Unreal editor."""
import unreal

FOLDER = "/Game/Generated"
Lib = unreal.MaterialEditingLibrary
Prop = unreal.MaterialProperty


def constant(material, value, prop, y):
    node = Lib.create_material_expression(material, unreal.MaterialExpressionConstant, -300, y)
    node.set_editor_property("r", value)
    Lib.connect_material_property(node, "", prop)


def make(name, build):
    path = f"{FOLDER}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    build(material)
    Lib.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    Lib.recompile_material(material)
    unreal.EditorAssetLibrary.save_asset(path)
    unreal.log(f"Made {path}")


def grain(material, scale, low, high, y):
    noise = Lib.create_material_expression(material, unreal.MaterialExpressionNoise, -800, y)
    noise.set_editor_property("scale", scale)
    noise.set_editor_property("levels", 3)
    noise.set_editor_property("output_min", low)
    noise.set_editor_property("output_max", high)
    return noise


def tint(material, color, noise):
    multiply = Lib.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 0)
    Lib.connect_material_expressions(color, "", multiply, "A")
    Lib.connect_material_expressions(noise, "", multiply, "B")
    Lib.connect_material_property(multiply, "", Prop.MP_BASE_COLOR)


def snow(material):
    color = Lib.create_material_expression(material, unreal.MaterialExpressionVertexColor, -800, 0)
    tint(material, color, grain(material, 0.12, 0.86, 1.0, 200))
    constant(material, 0.72, Prop.MP_ROUGHNESS, 300)
    constant(material, 0.35, Prop.MP_SPECULAR, 400)


def ice(material):
    color = Lib.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -800, 0)
    color.set_editor_property("constant", unreal.LinearColor(0.14, 0.42, 0.66, 1.0))
    tint(material, color, grain(material, 0.015, 0.55, 1.5, 200))
    constant(material, 0.12, Prop.MP_ROUGHNESS, 300)
    constant(material, 0.9, Prop.MP_SPECULAR, 400)


def block(material):
    color = Lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -800, 0)
    color.set_editor_property("parameter_name", "Color")
    Lib.connect_material_property(color, "", Prop.MP_BASE_COLOR)
    constant(material, 0.7, Prop.MP_ROUGHNESS, 300)


make("M_Block", block)
make("M_Snow", snow)
make("M_Ice", ice)

# Materials for snow, sparks and glow.
exec(open(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + "Scripts/make_effect_materials.py").read())

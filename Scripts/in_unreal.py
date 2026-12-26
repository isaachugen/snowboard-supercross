"""Runs all material and import scripts in one start of the Unreal editor. Scripts/mac.sh starts this file.

make_materials.py is first, because the others can use its materials. A failure in one script does not stop the others.
"""
import glob
import os
import runpy
import traceback

import unreal

here = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts")
first = os.path.join(here, "make_materials.py")
others = sorted(glob.glob(os.path.join(here, "make_*_materials.py")) + glob.glob(os.path.join(here, "import_*.py")))
for script in [first] + others:
    name = os.path.basename(script)
    unreal.log(f"SNOW ART: start {name}")
    try:
        runpy.run_path(script, run_name="__main__")
        unreal.log(f"SNOW ART: end {name}")
    except (Exception, SystemExit):
        unreal.log_warning(f"SNOW ART: {name} stopped: {traceback.format_exc()}")

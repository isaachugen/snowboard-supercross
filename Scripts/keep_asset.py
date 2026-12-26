"""Saves an asset and makes sure that it is on the disk. A sync program (iCloud) can hold a file for a moment, so it tries again."""
import os
import time

import unreal


def keep_asset(asset):
    """Raises an error if the asset is not on the disk, so that the script does not mark it as finished."""
    path = asset.get_path_name().split(".")[0]
    file = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()), path.removeprefix("/Game/") + ".uasset")
    for wait in (0.5, 2.0, 5.0, 0.0):
        before = os.path.getmtime(file) if os.path.exists(file) else 0.0
        if unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False) and os.path.exists(file) and os.path.getmtime(file) != before:
            return
        time.sleep(wait)
    raise RuntimeError(f"{path} was not saved")

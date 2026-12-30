"""Build the HDR cubemaps from the supplied Poly Haven panoramas."""
import os
import unreal as u

for name in ("MidtownNight", "MidtownDay"):
    item=u.AssetImportTask()
    item.set_editor_property("filename",os.path.abspath(os.path.join(u.Paths.project_dir(),"../MergeTools",name+".hdr")))
    item.set_editor_property("destination_path","/Game/Midtown")
    item.set_editor_property("automated",True)
    item.set_editor_property("save",True)
    item.set_editor_property("replace_existing",True)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([item])
    cube=u.EditorAssetLibrary.load_asset("/Game/Midtown/"+name)
    if not isinstance(cube,u.TextureCube): raise RuntimeError("Expected cubemap "+name+" received "+str(cube))
    u.log("Midtown HDRI "+str(cube))

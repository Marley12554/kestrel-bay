"""Run from Unreal's Python commandlet after fleet_mesh.py and fleet_finish.py.
The native factory loads the resulting classes as the physical road actors.
"""
import unreal as u
lib=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
directory='/Game/Vehicles'
lib.make_directory(directory)
def create(name,parent,index):
    path=directory+'/'+name
    if lib.does_asset_exist(path):
        bp=lib.load_asset(path)
    else:
        factory=u.BlueprintFactory()
        factory.set_editor_property("parent_class",parent)
        bp=tools.create_asset(name,directory,u.Blueprint,factory)
    if not bp:raise RuntimeError(path)
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    obj=u.get_default_object(bp.generated_class())
    obj.modify()
    obj.apply_fleet_defaults(index)
    if obj.get_editor_property('model_id')!=index or not obj.get_editor_property('body_material') or len(obj.get_editor_property('pivots'))!=6:
        raise RuntimeError('Invalid vehicle definition '+name)
    if not lib.save_loaded_asset(bp,False):raise RuntimeError('Could not save '+path)
    u.log("Built fleet Blueprint "+name+" "+str(obj.get_editor_property('mesh_source')))
    return bp.generated_class()
master=create("BP_MidtownVehicle",u.MidtownVehicle,0)
for slot,code in enumerate(["Electric","Roadster","Town","Taxi","Patrol","Grand","Crew","Cargo","BoxTruck","Transit","Medic","Engine","Hybrid","Luxe"]):
    create("BP_"+code,master,slot)

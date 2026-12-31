"""Author the Unreal materials before saving vehicle class defaults."""
from pathlib import Path
for tool in ("fleet_finish.py","vehicle_blueprints.py"):
    script=Path(__file__).with_name(tool)
    exec(compile(script.read_text(),str(script),'exec'),{'__file__':str(script),'__name__':'__main__'})

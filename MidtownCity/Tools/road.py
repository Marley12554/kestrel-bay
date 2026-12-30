"""Rebuild the wet street shader with Unreal's PythonScript commandlet."""
import os
import runpy
import unreal as ue
runpy.run_path(os.path.join(ue.Paths.project_content_dir(),"Python","init_unreal.py"))["build"](True)

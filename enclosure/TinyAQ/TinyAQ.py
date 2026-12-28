"""
TinyAQ enclosure builder (Fusion script).

Run it from Utilities > Add-Ins > Scripts and Add-Ins.
  - If the active design was made by this script, its user parameters (Modify > Change Parameters)
    are read back and the SAME design is rebuilt in place: change parameters -> run this script ->
    save (the previous geometry stays in the file's version history).
  - Otherwise a new design is created with the defaults in enclosure.py.
Print files are written to the 'print' folder next to this script.
"""
import os
import runpy
import traceback

import adsk.core
import adsk.fusion

HERE = os.path.dirname(os.path.abspath(__file__))
MODULE = os.path.join(HERE, 'enclosure.py')
OUT_DIR = os.path.join(HERE, 'print')


def rebuild():
    app = adsk.core.Application.get()
    defaults = runpy.run_path(MODULE)
    design = adsk.fusion.Design.cast(app.activeProduct)
    overrides = defaults['overrides_from_design'](design)
    ns = runpy.run_path(MODULE, init_globals={'OVERRIDES': overrides})
    ns['build'](HERE, design if overrides else None)
    files = ns['export_prints'](OUT_DIR)
    size = '%.1f x %.1f x %.1f mm' % (ns['W'], ns['D'], ns['H'])
    return overrides, files, size


def run(_context):
    ui = adsk.core.Application.get().userInterface
    try:
        overrides, files, size = rebuild()
        src = 'this design\'s parameters (rebuilt in place, save to keep)' if overrides else 'default parameters (new design)'
        ui.messageBox('TinyAQ built (%s) with %s.\n\nPrint files:\n%s'
                      % (size, src, '\n'.join(os.path.basename(f) for f in files)))
    except Exception:
        ui.messageBox('TinyAQ build failed:\n%s' % traceback.format_exc())

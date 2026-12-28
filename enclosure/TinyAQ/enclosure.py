"""
TinyAQ - Fusion 360 enclosure generator for a compact air-quality monitor:
Sensirion SEN66 + M5Stack NanoC6 + 1.3" I2C OLED.

  - Sensirion SEN66 lying horizontally at the BOTTOM, inlets/outlet facing FORWARD,
    face directly against the front wall (no seal), mounted "upside down" (outlet left, inlets right,
    Sensirion horizontal placement) so its cable connector sits right under the shelf cable notch.
    Openings match the sensor inlets/outlet. Two spring tongues cut into the cover's back plate hold it
    against the wall.

Tuned for a 0.6 mm nozzle / 0.3 mm layers: walls are 3 lines / 6 layers, slots >= 1 mm, no supports.
Base prints front-face down, cover prints back-face down.
  - heat shield shelf between the sensor and the electronics
  - 1.3" I2C OLED (landscape) drops in from the top into rails on the front wall, glass behind a window;
    the cover holds it down. Protoboard (pull-ups, caps, buck) hangs free on its wires.
  - M5Stack NanoC6 lowered into a cradle on the base and slid towards the LEFT wall, its USB-C end
    under a ledge (USB-C out of the left side); the cover holds its back and Grove end;
    its button (with the RGB LED under it) shows through a window in the cover top and is pressed
    with a narrow flexible tab
  - L-shaped cover (back + top) slides on from the back: a tongue on its top front edge goes into
    a slot in the front wall, two side clips snap into the side walls.
    The back is flat for 3M Command strips (no recesses: they would be an unsupported bridge
    with the cover printed back-face down).

Coordinates (mm): X = width (left -> right seen from the front), Y = depth (0 = front face),
Z = height (0 = bottom).

Every value in TUNABLES can be overridden: run with init_globals={'OVERRIDES': {name: value}}.
build() also writes them into the design as Fusion user parameters (Modify > Change Parameters);
TinyAQ.py reads them back from the active design and regenerates.
"""
import math
import os

import adsk.core
import adsk.fusion

MM = 0.1  # Fusion API works in cm

# ---------------------------------------------------------------- tunable parameters
# name, default, unit, description
TUNABLES = [
    ('wall', 1.8, 'mm', 'Wall thickness (3 lines of a 0.6 mm nozzle, 6 layers of 0.3 mm)'),
    ('layerHeight', 0.3, 'mm', 'Print layer height; press-fit features are snapped to it'),
    ('edgeRadius', 3.0, 'mm', 'Rounding of the front-to-back edges'),
    ('frontChamfer', 0.8, 'mm', 'Chamfer around the front face and the back face'),
    ('openingChamfer', 0.4, 'mm', 'Chamfer on the outside of the sensor and USB-C openings'),
    ('coverClearance', 0.25, 'mm', 'Cover to base fit clearance'),
    ('sensorLength', 55.2, 'mm', 'SEN66 length, measure yours (datasheet 55.2)'),
    ('sensorHeight', 25.6, 'mm', 'SEN66 width across the face, measure yours (datasheet 25.6)'),
    ('sensorClearance', 0.1, 'mm', 'SEN66 to side/bottom walls clearance (0.2 let it slide out)'),
    ('sensorWall', 0.9, 'mm', 'Front wall thickness in front of the SEN66 (3 layers of 0.3 mm)'),
    ('rearGap', 2.5, 'mm', 'Space behind the SEN66 (cable bend + springs)'),
    ('springPreload', 0.6, 'mm', 'How far the springs push into the SEN66 rear'),
    ('shelfThickness', 1.2, 'mm', 'Heat shield between sensor and electronics'),
    ('oledThickness', 3.15, 'mm', 'OLED module thickness, glass front to pcb back (measured 3.15)'),
    ('oledClearance', 0.1, 'mm', 'OLED in its rails (0.2 let it slide out)'),
    ('oledAAFromTop', 15.2, 'mm', 'OLED active-area centre measured from the header edge'),
    ('oledWindowW', 32.4, 'mm', 'OLED window width'),
    ('oledWindowH', 17.6, 'mm', 'OLED window height'),
    ('openingMargin', 0.5, 'mm', 'Extra size per side of the front openings over the sensor inlets/outlet'),
    ('nanoLength', 23.5, 'mm', 'NanoC6 length, USB-C end to Grove end (measured 23.5)'),
    ('nanoWidth', 12.0, 'mm', 'NanoC6 width (measured 12)'),
    ('nanoHeight', 9.45, 'mm', 'NanoC6 height, bottom to button face (measured 9.45)'),
    ('nanoBackWall', 1.5, 'mm', 'Cover holder thickness behind the NanoC6'),
    ('nanoUsbLedge', 9.0, 'mm', 'Base ledge over the NanoC6 top from its USB-C end (slide it under from the inside); stops at the button window'),
    ('nanoUsbFromTop', 3.1, 'mm', 'NanoC6 USB-C centre below its button face (port bottom at mid-height)'),
    ('nanoButtonFromUsb', 11.35, 'mm', 'NanoC6 button centre from its USB-C end'),
    ('nanoClearance', 0.1, 'mm', 'NanoC6 to its cradle walls and Grove-end stop'),
    ('groveBottom', 4.5, 'mm', 'Grove plug underside above the NanoC6 bottom face (the end stops stay below it)'),
    ('grovePlugTop', 11.0, 'mm', 'Grove plug latch top above the NanoC6 bottom face (measured 11)'),
    ('grovePlugW', 9.0, 'mm', 'Grove plug width across the NanoC6, incl. latch'),
    ('groveStopW', 4.0, 'mm', 'Cover Grove-end stop width (along the NanoC6), under / behind the plug'),
    ('snapClearance', 0.2, 'mm', 'Snap hook to its window in the side wall'),
    ('usbOpeningW', 12.2, 'mm', 'USB-C opening width'),
    ('usbOpeningH', 7.5, 'mm', 'USB-C opening height (plug overmold spec max 6.5)'),
    ('usbFillerClearance', 0.1, 'mm', 'Cover filler that closes the back of the USB-C opening, to the base'),
    ('cradleOverhang', 40.0, 'deg', 'NanoC6 cradle floor underside angle from horizontal'),
    ('ventWidth', 2.4, 'mm', 'Vent slot width'),
    ('ventPitch', 4.8, 'mm', 'Vent slot pitch (rib between slots = pitch - width, 4 lines at 0.6 mm)'),
    ('buttonWindowL', 9.0, 'mm', 'Window over the NanoC6 button/LED (along the NanoC6)'),
    ('buttonWindowW', 10.0, 'mm', 'Window over the NanoC6 button/LED (across)'),
    ('buttonTabW', 3.5, 'mm', 'Width of the button press tab'),
    ('buttonTabT', 1.2, 'mm', 'Thickness of the button press tab (2 lines; thinner = lighter press)'),
    ('buttonGap', 0.15, 'mm', 'Gap between the tab nub and the button'),
    ('cableNotchW', 4.0, 'mm', 'Width of the sensor cable notch in the heat shield'),
    ('cableNotchX', 6.0, 'mm', 'Cable notch centre from the sensor centre (connector side)'),
    ('springLength', 14.0, 'mm', 'Free length of the sensor spring tongues'),
]
_OV = globals().get('OVERRIDES') or {}
PRM = {n: float(_OV.get(n, d)) for n, d, _, _ in TUNABLES}

T = PRM['wall']
R_OUT = PRM['edgeRadius']
FRONT_CHAMFER = PRM['frontChamfer']
CLR = PRM['coverClearance']
SCLR = PRM['sensorClearance']

SEN_L, SEN_W, SEN_D = PRM['sensorLength'], PRM['sensorHeight'], 21.3   # SEN66: length (X), height (Z), depth (Y)
REAR_GAP = PRM['rearGap']
SHELF_T = PRM['shelfThickness']

OLED_W, OLED_H, OLED_T = 35.5, 33.6, PRM['oledThickness']
OLED_CLR = PRM['oledClearance']
OLED_AA_FROM_TOP = PRM['oledAAFromTop']
WIN_X, WIN_Z = PRM['oledWindowW'], PRM['oledWindowH']
OLED_HDR_DEPTH = 2.5       # wires soldered to the OLED header pads (no Dupont housings)

# interior
X_IN0 = T
X_IN1 = X_IN0 + SCLR + SEN_L + SCLR
Y_IN0 = T
SEN_FACE_Y = min(PRM['sensorWall'], Y_IN0)   # sensor sits in a pocket in the front wall
SEN_REAR_Y = SEN_FACE_Y + SEN_D
Y_LID = SEN_REAR_Y + REAR_GAP       # back plate inner face
Z_IN0 = T
SEN_Z0 = Z_IN0 + SCLR
SEN_Z1 = SEN_Z0 + SEN_W
SHELF_Z0 = SEN_Z1 + 0.2
SHELF_Z1 = SHELF_Z0 + SHELF_T
OLED_Z0 = SHELF_Z1 + 0.4 + OLED_CLR
OLED_Z1 = OLED_Z0 + OLED_H
Z_IN1 = OLED_Z1 + 0.4

W = X_IN1 + T
D = Y_LID + T
H = Z_IN1 + T
Z_SPLIT = H - R_OUT        # base side walls end here; the cover cap carries the rounded top edges
SEN_X0 = X_IN0 + SCLR
SEN_XC = SEN_X0 + SEN_L / 2
SEN_ZC = (SEN_Z0 + SEN_Z1) / 2

OLED_XC = SEN_XC
OLED_X0, OLED_X1 = OLED_XC - OLED_W / 2, OLED_XC + OLED_W / 2
OLED_Y1 = Y_IN0 + OLED_T                 # back of the OLED pcb
WIN_ZC = OLED_Z1 - OLED_AA_FROM_TOP

# NanoC6 in a base cradle, USB-C end against the left wall, logo/button face up
NANO_L, NANO_W, NANO_H = PRM['nanoLength'], PRM['nanoWidth'], PRM['nanoHeight']
NANO_BACK_WALL = PRM['nanoBackWall']
LAYER = PRM['layerHeight']
# as far back as the back lip allows; snapped so the front block top lands on a layer boundary
NCLR = PRM['nanoClearance']
NANO_X0 = X_IN0 + NCLR
NANO_X1 = NANO_X0 + NANO_L
NANO_Y0 = math.floor((Y_LID - 0.2 - NANO_BACK_WALL - NANO_W - NCLR) / LAYER) * LAYER + NCLR
NANO_Y1 = NANO_Y0 + NANO_W
USB_Y, USB_Z, USB_R = PRM['usbOpeningW'], PRM['usbOpeningH'], 3.0
NANO_USB_FROM_TOP = PRM['nanoUsbFromTop']
# as high as possible while keeping a full wall (T) between the USB-C opening and the cover cap
NANO_Z1 = min(Z_IN1 - 0.4, Z_SPLIT - T - USB_Z / 2 + NANO_USB_FROM_TOP)
NANO_Z0 = NANO_Z1 - NANO_H
NANO_PORT_Z = NANO_Z1 - NANO_USB_FROM_TOP
NANO_YC = (NANO_Y0 + NANO_Y1) / 2
CRADLE_OVERHANG_DEG = PRM['cradleOverhang']
GROVE_BOTTOM_Z = NANO_Z0 + PRM['groveBottom']
GROVE_TOP_Z = NANO_Z0 + PRM['grovePlugTop']
GROVE_Y0 = (NANO_Y0 + NANO_Y1) / 2 - PRM['grovePlugW'] / 2 - 0.3   # plug keep-out (+0.3 clearance)
GROVE_Y1 = (NANO_Y0 + NANO_Y1) / 2 + PRM['grovePlugW'] / 2 + 0.3
VENT_W, VENT_P = PRM['ventWidth'], PRM['ventPitch']

# NanoC6 button + RGB LED window and press tab in the cover cap
BTN_XC = NANO_X0 + PRM['nanoButtonFromUsb']
BTN_YC = NANO_YC
BTN_WIN_X, BTN_WIN_Y = PRM['buttonWindowL'], PRM['buttonWindowW']
BTN_TAB_W, BTN_TAB_T, BTN_GAP = PRM['buttonTabW'], PRM['buttonTabT'], PRM['buttonGap']

# cover side snap arms
ARM_T, ARM_LEN, HOOK = T, 10.0, 1.0
ARM_Z0, ARM_Z1 = SHELF_Z1 + 2.7, SHELF_Z1 + 10.7
ARM_Y_TIP = Y_LID - ARM_LEN
# cover top tongue -> slot in the front wall
TONGUE_X = (OLED_X0 + 2.0, OLED_X1 - 2.0)
TONGUE_L, TONGUE_T = 0.6, 0.7   # keeps >= 0.5 mm of front wall in front of the slot
# sensor face features (datasheet, u from the inlet end, v across the face) -> model, sensor flipped 180 deg
OPEN_M = PRM['openingMargin']
INLET_SQ = (6.7, 6.3, 7.0 + 2 * OPEN_M)      # sensor square inlet 7.0
INLET_RD = (6.7, 18.2, 6.0 + 2 * OPEN_M)     # sensor round inlet 6.0
OUTLET = (42.4, 12.8, 20.5 + 2 * OPEN_M)     # sensor fan ring 20.5
# leaf springs on flat areas of the SEN66 rear (from the STEP; X, nub Z relative to the sensor centre)
SPRINGS = [((20.0, 24.0), (-5.5, -2.0)), ((-26.0, -22.0), (-4.5, -1.0))]
SPRING_PRELOAD = PRM['springPreload']
SPRING_LEN = PRM['springLength']
# cable notch through the shelf, above the sensor connector
CABLE_NOTCH_X = (SEN_XC + PRM['cableNotchX'] - PRM['cableNotchW'] / 2, SEN_XC + PRM['cableNotchX'] + PRM['cableNotchW'] / 2)
BOTTOM_TONGUES_X = ((X_IN0 + 4.5, SEN_XC - 9.5), (SEN_XC + 9.5, X_IN1 - 4.5))


# ---------------------------------------------------------------- helpers
def spread(a, b, width, pitch):
    """Centres of as many slots (width, pitch) as fit in [a, b], centred in that span."""
    n = max(1, int((b - a - width) // pitch) + 1)
    c0 = (a + b) / 2 - (n - 1) * pitch / 2
    return [c0 + i * pitch for i in range(n)]


def P(x, y, z):
    return adsk.core.Point3D.create(x * MM, y * MM, z * MM)


def V(x, y, z):
    return adsk.core.Vector3D.create(x, y, z)


_AX = {'XY': 2, 'XZ': 1, 'YZ': 0}


class Sk:
    """Sketch on an origin plane, drawn in model coordinates.
    XY -> (x, y), XZ -> (x, z), YZ -> (y, z)."""

    def __init__(self, comp, plane, name):
        self.comp = comp
        self.plane = plane
        pl = {'XY': comp.xYConstructionPlane, 'XZ': comp.xZConstructionPlane,
              'YZ': comp.yZConstructionPlane}[plane]
        self.sk = comp.sketches.add(pl)
        self.sk.name = name
        self.sk.isComputeDeferred = True

    def p(self, a, b):
        pt = {'XY': (a, b, 0), 'XZ': (a, 0, b), 'YZ': (0, a, b)}[self.plane]
        return self.sk.modelToSketchSpace(P(*pt))

    def rect(self, a0, b0, a1, b1):
        self.sk.sketchCurves.sketchLines.addTwoPointRectangle(self.p(a0, b0), self.p(a1, b1))
        return self

    def rrect(self, a0, b0, a1, b1, r):
        if r <= 0:
            return self.rect(a0, b0, a1, b1)
        ln = self.sk.sketchCurves.sketchLines
        ar = self.sk.sketchCurves.sketchArcs
        k = r * (1 - math.cos(math.pi / 4))
        ln.addByTwoPoints(self.p(a0 + r, b0), self.p(a1 - r, b0))
        ln.addByTwoPoints(self.p(a1, b0 + r), self.p(a1, b1 - r))
        ln.addByTwoPoints(self.p(a1 - r, b1), self.p(a0 + r, b1))
        ln.addByTwoPoints(self.p(a0, b1 - r), self.p(a0, b0 + r))
        ar.addByThreePoints(self.p(a1 - r, b0), self.p(a1 - k, b0 + k), self.p(a1, b0 + r))
        ar.addByThreePoints(self.p(a1, b1 - r), self.p(a1 - k, b1 - k), self.p(a1 - r, b1))
        ar.addByThreePoints(self.p(a0 + r, b1), self.p(a0 + k, b1 - k), self.p(a0, b1 - r))
        ar.addByThreePoints(self.p(a0, b0 + r), self.p(a0 + k, b0 + k), self.p(a0 + r, b0))
        return self

    def circle(self, a, b, d):
        self.sk.sketchCurves.sketchCircles.addByCenterRadius(self.p(a, b), d / 2 * MM)
        return self

    def rrect_bottom(self, a0, b0, a1, b1, r):
        """Rectangle with only the two corners at b0 rounded."""
        ln = self.sk.sketchCurves.sketchLines
        ar = self.sk.sketchCurves.sketchArcs
        k = r * (1 - math.cos(math.pi / 4))
        ln.addByTwoPoints(self.p(a0 + r, b0), self.p(a1 - r, b0))
        ln.addByTwoPoints(self.p(a1, b0 + r), self.p(a1, b1))
        ln.addByTwoPoints(self.p(a1, b1), self.p(a0, b1))
        ln.addByTwoPoints(self.p(a0, b1), self.p(a0, b0 + r))
        ar.addByThreePoints(self.p(a1 - r, b0), self.p(a1 - k, b0 + k), self.p(a1, b0 + r))
        ar.addByThreePoints(self.p(a0, b0 + r), self.p(a0 + k, b0 + k), self.p(a0 + r, b0))
        return self

    def poly(self, pts):
        ln = self.sk.sketchCurves.sketchLines
        for i in range(len(pts)):
            ln.addByTwoPoints(self.p(*pts[i]), self.p(*pts[(i + 1) % len(pts)]))
        return self

    def extrude(self, a, b, op, bodies=None, name=None):
        """Extrude every profile from model coordinate a to b along the plane-normal axis."""
        sk = self.sk
        sk.isComputeDeferred = False
        n = sk.xDirection.crossProduct(sk.yDirection)
        nc = [n.x, n.y, n.z][_AX[self.plane]]
        profs = adsk.core.ObjectCollection.create()
        for pr in sk.profiles:
            profs.add(pr)
        if profs.count == 0:
            raise RuntimeError('sketch %s has no profiles' % sk.name)
        ext = self.comp.features.extrudeFeatures
        inp = ext.createInput(profs, op)
        inp.startExtent = adsk.fusion.OffsetStartDefinition.create(
            adsk.core.ValueInput.createByReal(a * MM * nc))
        dist = (b - a) * MM * nc
        inp.setOneSideExtent(
            adsk.fusion.DistanceExtentDefinition.create(adsk.core.ValueInput.createByReal(abs(dist))),
            adsk.fusion.ExtentDirections.PositiveExtentDirection if dist > 0
            else adsk.fusion.ExtentDirections.NegativeExtentDirection)
        if bodies:
            inp.participantBodies = bodies
        f = ext.add(inp)
        if name:
            f.name = name
        return f


NEW = adsk.fusion.FeatureOperations.NewBodyFeatureOperation
JOIN = adsk.fusion.FeatureOperations.JoinFeatureOperation
CUT = adsk.fusion.FeatureOperations.CutFeatureOperation
DIFF = adsk.fusion.BooleanTypes.DifferenceBooleanType


def tbox(x0, y0, z0, x1, y1, z1):
    obb = adsk.core.OrientedBoundingBox3D.create(
        P((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), V(1, 0, 0), V(0, 1, 0),
        abs(x1 - x0) * MM, abs(y1 - y0) * MM, abs(z1 - z0) * MM)
    return adsk.fusion.TemporaryBRepManager.get().createBox(obb)


def add_base_bodies(comp, named_tbodies, feat_name):
    bf = comp.features.baseFeatures.add()
    bf.name = feat_name
    bf.startEdit()
    for _, tb in named_tbodies:
        comp.bRepBodies.add(tb, bf)
    bf.finishEdit()
    out = {}
    for (name, _), b in zip(named_tbodies, bf.bodies):
        b.name = name
        out[name] = b
    return out


def matrix(origin_mm, xa, ya, za):
    m = adsk.core.Matrix3D.create()
    m.setWithCoordinateSystem(P(*origin_mm), V(*xa), V(*ya), V(*za))
    return m


def combine(comp, target, tools, op, name):
    col = adsk.core.ObjectCollection.create()
    for t in tools:
        col.add(t)
    inp = comp.features.combineFeatures.createInput(target, col)
    inp.operation = op
    inp.isKeepToolBodies = False
    f = comp.features.combineFeatures.add(inp)
    f.name = name
    return f


def chamfer_edges(comp, edges, dist, name):
    ch = comp.features.chamferFeatures.createInput2()
    ch.chamferEdgeSets.addEqualDistanceChamferEdgeSet(edges, adsk.core.ValueInput.createByReal(dist * MM), True)
    f = comp.features.chamferFeatures.add(ch)
    f.name = name
    return f


def edges_in_box(body, axis, value, box):
    """Edges lying in the plane axis=value whose bounding box is inside box (mm, per axis (lo, hi))."""
    edges = adsk.core.ObjectCollection.create()
    for e in body.edges:
        bb = e.boundingBox
        lo = (bb.minPoint.x / MM, bb.minPoint.y / MM, bb.minPoint.z / MM)
        hi = (bb.maxPoint.x / MM, bb.maxPoint.y / MM, bb.maxPoint.z / MM)
        if abs(lo[axis] - value) > 1e-3 or abs(hi[axis] - value) > 1e-3:
            continue
        if all(box[i][0] - 0.05 <= lo[i] and hi[i] <= box[i][1] + 0.05 for i in range(3) if i != axis):
            edges.add(e)
    return edges


def outer_loop_edges(body, face_test):
    edges = adsk.core.ObjectCollection.create()
    for f in body.faces:
        if face_test(f):
            for lp in f.loops:
                if lp.isOuter:
                    for e in lp.edges:
                        edges.add(e)
    return edges


def new_comp(root, name):
    occ = root.occurrences.addNewComponent(adsk.core.Matrix3D.create())
    occ.component.name = name
    return occ


def is_plane_at(f, axis, value):
    g = f.geometry
    if not isinstance(g, adsk.core.Plane):
        return False
    n = [g.normal.x, g.normal.y, g.normal.z][axis]
    bb = f.boundingBox
    lo = [bb.minPoint.x, bb.minPoint.y, bb.minPoint.z][axis]
    hi = [bb.maxPoint.x, bb.maxPoint.y, bb.maxPoint.z][axis]
    return abs(abs(n) - 1) < 1e-6 and abs(lo - value * MM) < 1e-5 and abs(hi - value * MM) < 1e-5


# ---------------------------------------------------------------- build
def clear_design(design):
    """Remove everything a previous build created, so the same document can be rebuilt in place."""
    root = design.rootComponent
    for occ in list(root.occurrences):
        occ.deleteMe()
    for p in list(design.userParameters):
        p.deleteMe()


def build(steps_dir, design=None):
    """Build TinyAQ. With design=None a new document is created; otherwise that design is cleared and
    rebuilt in place (so saving it adds a new version of the same file)."""
    app = adsk.core.Application.get()
    if design is None:
        doc = app.documents.add(adsk.core.DocumentTypes.FusionDesignDocumentType)
        design = adsk.fusion.Design.cast(app.activeProduct)
        design.designType = adsk.fusion.DesignTypes.ParametricDesignType
        design.designIntent = adsk.fusion.DesignIntentTypes.HybridDesignIntentType
    else:
        doc = design.parentDocument
        doc.activate()
        clear_design(design)
    root = design.rootComponent
    tbm = adsk.fusion.TemporaryBRepManager.get()
    im = app.importManager
    for n, _, unit, desc in TUNABLES:
        design.userParameters.add(n, adsk.core.ValueInput.createByString('%g %s' % (PRM[n], unit)), unit, desc)

    # ================================================================ BASE (front, sides, bottom)
    bc = new_comp(root, 'TinyAQ Base').component
    Sk(bc, 'XZ', 'outline').rrect(0, 0, W, H, R_OUT).extrude(0, Y_LID, NEW, name='Shell block')
    base = bc.bRepBodies.item(0)
    base.name = 'TinyAQ Base'
    chamfer_edges(bc, outer_loop_edges(base, lambda f: is_plane_at(f, 1, 0.0)), FRONT_CHAMFER, 'Front edge chamfer')
    Sk(bc, 'XZ', 'cavity').rrect(X_IN0, Z_IN0, X_IN1, Z_IN1, R_OUT - T) \
        .extrude(Y_IN0, Y_LID + 1, CUT, [base], 'Cavity')
    # thin the front wall where the sensor sits, so its inlets are as close to the outside as possible
    if SEN_FACE_Y < Y_IN0:
        Sk(bc, 'XZ', 'sensor pocket').rrect_bottom(X_IN0, Z_IN0, X_IN1, SHELF_Z0, R_OUT - T) \
            .extrude(SEN_FACE_Y, Y_IN0 + 0.1, CUT, [base], 'Thin wall at the sensor')
    Sk(bc, 'XZ', 'top opening').rect(-1, Z_SPLIT, W + 1, H + 1) \
        .extrude(Y_IN0, Y_LID + 1, CUT, [base], 'Top opening (cover cap)')
    Sk(bc, 'XZ', 'tongue slot').rect(TONGUE_X[0] - 0.3, Z_IN1, TONGUE_X[1] + 0.3, Z_IN1 + TONGUE_T + 0.2) \
        .extrude(Y_IN0 - TONGUE_L - 0.2, Y_IN0 + 0.1, CUT, [base], 'Cover tongue slot')

    # sensor openings, matched to the sensor's own inlets/outlet
    def uv(u, v):   # datasheet face coords -> model, referenced to the sensor centre (robust to size)
        return SEN_XC - (u - 55.2 / 2), SEN_ZC + (v - 25.6 / 2)
    s = Sk(bc, 'XZ', 'sensor openings')
    x, z = uv(INLET_SQ[0], INLET_SQ[1])
    s.rrect(x - INLET_SQ[2] / 2, z - INLET_SQ[2] / 2, x + INLET_SQ[2] / 2, z + INLET_SQ[2] / 2, 0.6)
    x, z = uv(INLET_RD[0], INLET_RD[1])
    s.circle(x, z, INLET_RD[2])
    x, z = uv(OUTLET[0], OUTLET[1])
    s.circle(x, z, OUTLET[2])
    s.extrude(-1, Y_IN0 + 0.05, CUT, [base], 'Sensor openings')

    # heat shield shelf with a notch for the sensor cable behind the sensor
    Sk(bc, 'XY', 'shelf').rect(X_IN0 - 0.5, Y_IN0 - 0.5, X_IN1 + 0.5, Y_LID - 0.2) \
        .extrude(SHELF_Z0, SHELF_Z1, JOIN, [base], 'Heat shield shelf')
    Sk(bc, 'XY', 'cable notch').rrect(CABLE_NOTCH_X[0], SEN_REAR_Y - 0.1, CABLE_NOTCH_X[1], Y_LID + 1.0, 0.8) \
        .extrude(SHELF_Z0 - 0.5, SHELF_Z1 + 0.5, CUT, [base], 'Cable notch')

    # OLED rails: drop in from the top, glass against the front wall, lips behind the pcb edges
    fr = OLED_CLR
    # The base prints front-face down, so the lips get a 45 deg underside (no support needed).
    # The slope passes the pcb edge at exactly `fr` behind the pcb, and overlaps the pcb by 1 mm.
    lip_top = OLED_Y1 + fr + 1.0
    run = lip_top - OLED_Y1
    s = Sk(bc, 'XY', 'oled rails')
    s.rect(OLED_X0 - fr - 1.2, Y_IN0 - 0.1, OLED_X0 - fr, lip_top)
    s.poly([(OLED_X0 - fr, OLED_Y1), (OLED_X0 - fr, lip_top), (OLED_X0 - fr + run, lip_top)])
    s.rect(OLED_X1 + fr, Y_IN0 - 0.1, OLED_X1 + fr + 1.2, lip_top)
    s.poly([(OLED_X1 + fr, OLED_Y1), (OLED_X1 + fr - run, lip_top), (OLED_X1 + fr, lip_top)])
    s.extrude(SHELF_Z1 - 0.1, Z_IN1, JOIN, [base], 'OLED rails')
    Sk(bc, 'XZ', 'oled seat').rect(OLED_X0 - fr, SHELF_Z1 - 0.1, OLED_X1 + fr, OLED_Z0 - fr) \
        .extrude(Y_IN0 - 0.1, OLED_Y1, JOIN, [base], 'OLED seat')
    Sk(bc, 'XZ', 'oled window').rrect(OLED_XC - WIN_X / 2, WIN_ZC - WIN_Z / 2, OLED_XC + WIN_X / 2, WIN_ZC + WIN_Z / 2, 0.6) \
        .extrude(-1, T + 1, CUT, [base], 'OLED window')

    # side windows for the cover snap arms
    sc = PRM['snapClearance']
    Sk(bc, 'YZ', 'snap windows').rect(ARM_Y_TIP - sc, ARM_Z0 - 2 * sc, ARM_Y_TIP + 3.0 + sc, ARM_Z1 + 2 * sc) \
        .extrude(-1, W + 1, CUT, [base], 'Snap windows')


    # NanoC6 cradle on the base (drops in from the top). The base prints front-face down, so the
    # floor grows out of the left wall / front wall with a 45 deg underside left of the OLED rail.
    # The angled edge is placed as far back as possible: it only has to reach the Grove end.
    xr = OLED_X0 - OLED_CLR - 0.6                   # runs into the OLED rail: one solid, no extra walls
    ex0, ex1 = NANO_X1 + NCLR, NANO_X1 + NCLR + PRM['groveStopW']   # Grove-end stop (on the cover)
    fx1 = NANO_X1 + NCLR + 2.0                       # cradle floor reaches just past the Grove end
    fz0, fz1 = NANO_Z0 - 1.3, NANO_Z0 - 0.05   # 1.25 mm = 2 lines
    k = math.tan(math.radians(CRADLE_OVERHANG_DEG))
    y_xr = OLED_Y1 + OLED_CLR + 0.3                  # slope starts right behind the OLED pcb
    y_fx = y_xr + k * (fx1 - xr)                     # floor reaches the Grove-end stop here
    Sk(bc, 'XY', 'nano floor').poly([(X_IN0, Y_IN0), (xr, Y_IN0), (xr, y_xr), (fx1, y_fx),
                                     (fx1, Y_LID - 0.2), (X_IN0, Y_LID - 0.2)]) \
        .extrude(fz0, fz1, JOIN, [base], 'NanoC6 floor')
    # front block, full NanoC6 height: grows from the front wall left of the OLED rail and, behind the
    # OLED pcb, out of the rail at the same overhang angle as the floor (no supports)
    yb = NANO_Y0 - NCLR
    xb = xr + (yb - y_xr) / k                        # how far right the block reaches at its back face
    Sk(bc, 'XY', 'nano front block').poly([(X_IN0, Y_IN0), (xr, Y_IN0), (xr, y_xr), (xb, yb), (X_IN0, yb)]) \
        .extrude(fz1 - 0.1, NANO_Z1, JOIN, [base], 'NanoC6 front block')
    # USB-end ledge over the NanoC6 top: the NanoC6 goes in shifted towards the Grove end and is slid
    # left under it, against the left wall. It grows straight up from the front wall when printed
    # front-face down (no overhang) and joins the front block; it stops short of the cover's holder.
    ledge_y1 = max(GROVE_Y1, BTN_YC + BTN_WIN_Y / 2) - CLR   # cover hold-down lip starts behind this
    zl = NANO_Z1 + 0.2
    Sk(bc, 'YZ', 'nano usb ledge').poly([(Y_IN0, NANO_Z1 - 0.1), (yb, NANO_Z1 - 0.1), (yb, zl), (ledge_y1, zl),
                                         (ledge_y1, Z_SPLIT), (Y_IN0, Z_SPLIT)]) \
        .extrude(X_IN0 - 0.1, min(X_IN0 + PRM['nanoUsbLedge'], BTN_XC - BTN_WIN_X / 2), JOIN, [base], 'NanoC6 USB-end ledge')
    # nothing at the Grove end or behind the NanoC6 on the base: the cover's holder block does that

    # USB-C through the left wall. It runs out of the base's back edge (the cover's back plate closes
    # it), so there is no thin sliver or bridge behind it when the base prints front-face down.
    Sk(bc, 'YZ', 'usb-c').rrect(NANO_YC - USB_Y / 2, NANO_PORT_Z - USB_Z / 2, Y_LID + USB_R + 1, NANO_PORT_Z + USB_Z / 2, USB_R) \
        .extrude(-1, X_IN0 + 0.01, CUT, [base], 'USB-C opening')
    # behind the USB-end ledge the strip of left wall above the notch would stand alone (a thin spire
    # when printed front-face down), so the base stops there and the cover carries that strip
    Sk(bc, 'YZ', 'usb-c top strip').rect(ledge_y1, NANO_PORT_Z + USB_Z / 2 - 0.5, D + 1, Z_SPLIT + 1) \
        .extrude(-1, X_IN0 + 0.01, CUT, [base], 'USB-C top strip to cover')

    # vents: electronics compartment (right wall). Slots run along Y = vertical when the base prints
    # front-face down, so their round ends are small arches instead of long bridges.
    s = Sk(bc, 'YZ', 'side vents')
    for zc in spread(ARM_Z1 + 3, Z_SPLIT - 3, VENT_W, VENT_P):
        s.rrect(OLED_Y1 + 3.0, zc - VENT_W / 2, Y_LID - 3.0, zc + VENT_W / 2, VENT_W / 2 - 0.01)
    s.extrude(X_IN1 - 1, W + 1, CUT, [base], 'Side vents')

    # soften the OLED window
    edges = adsk.core.ObjectCollection.create()
    for e in base.edges:
        bb = e.boundingBox
        if abs(bb.minPoint.y) < 1e-5 and abs(bb.maxPoint.y) < 1e-5 \
                and (OLED_XC - WIN_X / 2 - 0.1) * MM <= bb.minPoint.x and bb.maxPoint.x <= (OLED_XC + WIN_X / 2 + 0.1) * MM \
                and (WIN_ZC - WIN_Z / 2 - 0.1) * MM <= bb.minPoint.z and bb.maxPoint.z <= (WIN_ZC + WIN_Z / 2 + 0.1) * MM:
            edges.add(e)
    chamfer_edges(bc, edges, 0.6, 'OLED window chamfer')

    # soften the sensor openings (front) and the USB-C opening (left side)
    oc = PRM['openingChamfer']
    if oc > 0:
        col = adsk.core.ObjectCollection.create()
        for u, v, size in (INLET_SQ, INLET_RD, OUTLET):
            x, z = uv(u, v)
            for e in edges_in_box(base, 1, 0.0, ((x - size / 2, x + size / 2), None, (z - size / 2, z + size / 2))):
                col.add(e)
        chamfer_edges(bc, col, oc, 'Sensor opening chamfer')
        usb = edges_in_box(base, 0, 0.0, (None, (NANO_YC - USB_Y / 2, Y_LID),
                                          (NANO_PORT_Z - USB_Z / 2, NANO_PORT_Z + USB_Z / 2)))
        chamfer_edges(bc, usb, oc, 'USB-C opening chamfer')

    # ================================================================ COVER (L: back + top)
    cc = new_comp(root, 'TinyAQ Cover').component
    Sk(cc, 'XZ', 'cover outline').rrect(0, 0, W, H, R_OUT).extrude(Y_IN0 + 0.15, D, NEW, name='Cover block')
    cov = cc.bRepBodies.item(0)
    cov.name = 'TinyAQ Cover'
    chamfer_edges(cc, outer_loop_edges(cov, lambda f: is_plane_at(f, 1, D)), FRONT_CHAMFER, 'Back edge chamfer')
    Sk(cc, 'XZ', 'cover cut below cap').rect(-1, -1, W + 1, Z_SPLIT) \
        .extrude(Y_IN0, Y_LID, CUT, [cov], 'Keep back + cap')
    Sk(cc, 'XZ', 'cover hollow').rrect(X_IN0, Z_IN0, X_IN1, Z_IN1, R_OUT - T) \
        .extrude(Y_IN0, Y_LID, CUT, [cov], 'Hollow')
    # tongue into the front wall slot
    Sk(cc, 'XZ', 'tongue').rect(TONGUE_X[0], Z_IN1 + 0.05, TONGUE_X[1], Z_IN1 + TONGUE_T) \
        .extrude(Y_IN0 + 0.2, Y_IN0 - TONGUE_L, JOIN, [cov], 'Front tongue')
    # OLED hold-down pads (corners only, header pads stay free)
    s = Sk(cc, 'XY', 'oled hold-down')
    s.rect(OLED_X0 + 1.0, Y_IN0 + 0.4, OLED_X0 + 7.0, OLED_Y1 - 0.2)
    s.rect(OLED_X1 - 7.0, Y_IN0 + 0.4, OLED_X1 - 1.0, OLED_Y1 - 0.2)
    s.extrude(OLED_Z1 + 0.15, Z_IN1 + 0.01, JOIN, [cov], 'OLED hold-down')
    # top vents above the electronics (slots along Y print without bridging)
    s = Sk(cc, 'XY', 'top vents')
    for xc in spread(NANO_X1 + 5.3, X_IN1 - 2.2, VENT_W, VENT_P):
        s.rrect(xc - VENT_W / 2, OLED_Y1 + 5.0, xc + VENT_W / 2, Y_LID - 2.5, VENT_W / 2 - 0.01)
    s.extrude(Z_IN1 - 1, H + 1, CUT, [cov], 'Top vents')
    # window over the NanoC6 button (RGB LED shows through) + narrow press tab. The tab grows from the
    # window's back edge, so with the cover printed back-face down every layer sits on the one below.
    # A thin flush section flexes; past it, the press block drops to the button along a ramp at the
    # cradle overhang angle (a hanging nub would be a pure overhang in that print orientation).
    bx0, bx1 = BTN_XC - BTN_WIN_X / 2, BTN_XC + BTN_WIN_X / 2
    by1 = BTN_YC + BTN_WIN_Y / 2
    hw = BTN_TAB_W / 2
    s = Sk(cc, 'XY', 'button window')
    s.rrect(bx0, BTN_YC - BTN_WIN_Y / 2, bx1, by1, 1.0)
    s.extrude(Z_IN1 - 1, H + 1, CUT, [cov], 'Button window')
    kb = math.tan(math.radians(CRADLE_OVERHANG_DEG))
    zc = NANO_Z1 + BTN_GAP                            # press face, just above the button
    yc0, yc1 = BTN_YC - 3.0, BTN_YC - 1.0             # press face on the button cap (cap is +-3.6)
    y_ramp = yc1 + kb * (H - BTN_TAB_T - zc)          # ramp meets the thin flexing section here
    assert y_ramp < by1 - 1.0, 'button press ramp leaves no flexing length'
    Sk(cc, 'XY', 'button tab').rect(BTN_XC - hw, y_ramp - 0.01, BTN_XC + hw, by1 + 0.01) \
        .extrude(H - BTN_TAB_T, H, JOIN, [cov], 'Button tab')
    Sk(cc, 'YZ', 'button press block').poly([(yc0, H), (yc0, zc), (yc1, zc), (y_ramp, H - BTN_TAB_T), (y_ramp, H)]) \
        .extrude(BTN_XC - hw, BTN_XC + hw, JOIN, [cov], 'Button press block')   # joins the tab
    Sk(cc, 'XY', 'button dimple').circle(BTN_XC, (yc0 + yc1) / 2, hw - 0.4) \
        .extrude(H - 0.3, H + 1, CUT, [cov], 'Button dimple')
    # NanoC6 holder: one plain block off the back plate, so every print layer here is a single island.
    # It fills behind the NanoC6 down to just above the cradle floor (pushing it forward as the cover
    # slides on), has a hold-down lip over its back edge, and at the Grove end a stop under the Grove
    # plug plus a column behind it. Everything stays behind the plug keep-out (up to its latch) and
    # behind the base's USB-end ledge.
    yA = NANO_Y1 + 0.05                                # back face of the NanoC6
    yh = ledge_y1 + CLR                               # hold-down lip front edge
    zA = fz1 + 0.25                                   # just above the cradle floor
    Sk(cc, 'YZ', 'nano holder').poly([(Y_LID + 0.01, zA), (yA, zA), (yA, NANO_Z1 + 0.2),
                                      (yh, NANO_Z1 + 0.2), (yh, Z_IN1 + 0.01), (Y_LID + 0.01, Z_IN1 + 0.01)]) \
        .extrude(X_IN0 + CLR, ex1, JOIN, [cov], 'NanoC6 holder')
    Sk(cc, 'XZ', 'nano holder cap corner').rect(X_IN0 - 0.1, Z_SPLIT, X_IN0 + CLR + 0.01, Z_IN1 + 0.01) \
        .extrude(Y_LID + 0.01, yh, JOIN, [cov], 'NanoC6 holder into cap side')   # above the base wall
    Sk(cc, 'XZ', 'nano grove stop').rect(ex0, zA, ex1, GROVE_BOTTOM_Z - 0.3) \
        .extrude(yA + 0.01, NANO_Y0 + 1.0, JOIN, [cov], 'NanoC6 Grove-end stop')       # under the plug
    Sk(cc, 'XZ', 'nano grove column').rect(ex0, zA, ex1, Z_IN1 + 0.01) \
        .extrude(yA + 0.01, GROVE_Y1, JOIN, [cov], 'NanoC6 Grove-end column')          # behind the plug
    # USB-C opening: the base's notch runs out of its back edge (so the base has no thin sliver to
    # print); this filler slides into that open end and its rounded face completes the slot.
    ufc, utip = PRM['usbFillerClearance'], 0.6       # keep the filler's tips >= 1 line thick
    uy0, uy1 = NANO_YC - USB_Y / 2, NANO_YC + USB_Y / 2
    uz0, uz1 = NANO_PORT_Z - USB_Z / 2, NANO_PORT_Z + USB_Z / 2
    fy0 = uy1 - USB_R + math.sqrt(max(USB_R ** 2 - (USB_R - ufc - utip) ** 2, 0.0))
    Sk(cc, 'YZ', 'usb filler').rect(fy0, uz0 + ufc, Y_LID + 0.01, Z_SPLIT + 0.01) \
        .extrude(0, X_IN0, JOIN, [cov], 'USB-C notch filler')
    # the wall strip over the notch behind the base's USB-end ledge (cut from the base), up into the cap
    Sk(cc, 'YZ', 'usb top strip').rect(yh, uz1, fy0 + 0.01, Z_SPLIT + 0.01) \
        .extrude(0, X_IN0, JOIN, [cov], 'USB-C top strip')
    Sk(cc, 'YZ', 'usb filler round').rrect(uy0, uz0, uy1, uz1, USB_R) \
        .extrude(-1, X_IN0 + 0.01, CUT, [cov], 'USB-C filler rounded end')
    # inside the left wall the filler joins the holder block behind the NanoC6 and the hold-down lip
    # above it, so filler, top strip, holder and cap print as one island
    s = Sk(cc, 'YZ', 'usb filler link')
    s.rect(yA, uz0 + ufc, Y_LID + 0.01, Z_SPLIT + 0.01)
    s.rect(yh, NANO_Z1 + 0.2, yA + 0.01, Z_SPLIT + 0.01)
    s.extrude(X_IN0 - 0.01, X_IN0 + CLR + 0.01, JOIN, [cov], 'USB-C filler to holder')
    if PRM['openingChamfer'] > 0:
        arcs = adsk.core.ObjectCollection.create()
        for e in edges_in_box(cov, 0, 0.0, (None, (yh, uy1), (uz0, uz1))):
            g = e.geometry
            if isinstance(g, adsk.core.Arc3D) or (isinstance(g, adsk.core.Line3D)
                                                  and abs(g.startPoint.z - uz1 * MM) < 1e-5
                                                  and abs(g.endPoint.z - uz1 * MM) < 1e-5):
                arcs.add(e)   # rounded end and the top edge of the slot
        if arcs.count:
            chamfer_edges(cc, arcs, PRM['openingChamfer'], 'USB-C filler chamfer')
    # bottom alignment tongues
    s = Sk(cc, 'XY', 'bottom tongues')
    for x0, x1 in BOTTOM_TONGUES_X:
        s.rect(x0, SEN_REAR_Y + 0.4, x1, Y_LID + 0.01)
    s.extrude(Z_IN0 + CLR, Z_IN0 + CLR + 1.2, JOIN, [cov], 'Bottom tongues')   # 2 lines thick
    # side snap arms with outward hooks
    xa0, xa1 = X_IN0 + CLR, X_IN1 - CLR
    s = Sk(cc, 'XY', 'snap arms')
    s.rect(xa0, ARM_Y_TIP, xa0 + ARM_T, Y_LID + 0.01)
    s.rect(xa1 - ARM_T, ARM_Y_TIP, xa1, Y_LID + 0.01)
    s.poly([(xa0, ARM_Y_TIP), (xa0 - HOOK, ARM_Y_TIP + 2.0), (xa0 - HOOK, ARM_Y_TIP + 3.0), (xa0, ARM_Y_TIP + 3.0)])
    s.poly([(xa1, ARM_Y_TIP), (xa1 + HOOK, ARM_Y_TIP + 2.0), (xa1 + HOOK, ARM_Y_TIP + 3.0), (xa1, ARM_Y_TIP + 3.0)])
    s.extrude(ARM_Z0, ARM_Z1, JOIN, [cov], 'Snap arms')
    # spring tongues cut into the back plate (print flat, no supports); a nub on each presses the
    # SEN66 rear against the front wall
    ssw = 1.0
    for i, ((dx0, dx1), (nz0, nz1)) in enumerate(SPRINGS):
        x0, x1 = SEN_XC + dx0, SEN_XC + dx1
        if nz0 + nz1 < 0:   # nub below centre -> free end at the bottom, root above
            free = SEN_ZC + nz0 - 1.0
            zroot = free + SPRING_LEN
            u = [(x0 - ssw, free - ssw, x0, zroot), (x1, free - ssw, x1 + ssw, zroot), (x0, free - ssw, x1, free)]
        else:               # nub above centre -> free end at the top, root below
            free = SEN_ZC + nz1 + 1.0
            zroot = free - SPRING_LEN
            u = [(x0 - ssw, zroot, x0, free + ssw), (x1, zroot, x1 + ssw, free + ssw), (x0, free, x1, free + ssw)]
        s = Sk(cc, 'XZ', 'spring slot %d' % i)
        for r in u:
            s.rect(*r)
        s.extrude(Y_LID - 0.5, D + 1, CUT, [cov], 'Spring slot %d' % (i + 1))
        Sk(cc, 'XZ', 'spring nub %d' % i).rrect(x0 + 0.5, SEN_ZC + nz0, x1 - 0.5, SEN_ZC + nz1, 0.6) \
            .extrude(Y_LID + 0.01, SEN_REAR_Y - SPRING_PRELOAD, JOIN, [cov], 'Spring nub %d' % (i + 1))
    # ================================================================ REFERENCES (not printed)
    mc = new_comp(root, 'REF OLED').component
    oy = Y_IN0
    add_base_bodies(mc, [
        ('OLED glass', tbox(OLED_XC - 16.7, oy, OLED_Z1 - 29.7, OLED_XC + 16.7, oy + 1.4, OLED_Z1 - 5.2)),
        ('OLED pcb', tbox(OLED_X0, oy + 1.4, OLED_Z0, OLED_X1, OLED_Y1, OLED_Z1)),
        ('OLED wires on header', tbox(OLED_XC - 5.08, OLED_Y1, OLED_Z1 - 2.54, OLED_XC + 5.08, OLED_Y1 + OLED_HDR_DEPTH, OLED_Z1)),
    ], 'OLED mock-up')

    # NanoC6 reference model (measured size, USB-C / Grove at the ends, button on logo face)
    nc = new_comp(root, 'REF NanoC6').component
    Sk(nc, 'XY', 'nano body').rrect(NANO_X0, NANO_Y0, NANO_X1, NANO_Y1, 1.5) \
        .extrude(NANO_Z0, NANO_Z1, NEW, name='NanoC6 body')
    nano = nc.bRepBodies.item(0)
    nano.name = 'NanoC6'
    Sk(nc, 'YZ', 'usb-c receptacle').rrect(NANO_YC - 4.47, NANO_PORT_Z - 1.63, NANO_YC + 4.47, NANO_PORT_Z + 1.63, 1.6) \
        .extrude(NANO_X0 - 0.1, NANO_X0 + 7.0, CUT, [nano], 'USB-C receptacle')
    Sk(nc, 'YZ', 'grove socket').rect(NANO_YC - 4.3, GROVE_BOTTOM_Z, NANO_YC + 4.3, min(GROVE_BOTTOM_Z + 4.6, NANO_Z1 - 0.3)) \
        .extrude(NANO_X1 - 6.0, NANO_X1 + 0.1, CUT, [nano], 'Grove socket')
    # Grove plug outside the socket, with its latch on top (keep-out for the end stops)
    Sk(nc, 'YZ', 'grove plug').rect(GROVE_Y0 + 0.3, GROVE_BOTTOM_Z, GROVE_Y1 - 0.3, GROVE_TOP_Z) \
        .extrude(NANO_X1 + 0.05, NANO_X1 + 8.0, NEW, name='Grove plug')
    nc.bRepBodies.item(nc.bRepBodies.count - 1).name = 'Grove plug'
    Sk(nc, 'XY', 'button').rrect(NANO_X0 + 9.7, NANO_YC - 4.1, NANO_X0 + 17.0, NANO_YC + 4.1, 1.0) \
        .extrude(NANO_Z1 - 0.3, NANO_Z1 + 0.01, CUT, [nano], 'Button outline')
    Sk(nc, 'XY', 'button cap').rrect(NANO_X0 + 10.2, NANO_YC - 3.6, NANO_X0 + 16.5, NANO_YC + 3.6, 0.8) \
        .extrude(NANO_Z1 - 0.3, NANO_Z1 - 0.1, JOIN, [nano], 'Button')

    for b in list(mc.bRepBodies) + list(nc.bRepBodies):
        b.opacity = 0.6

    # ================================================================ TEST COUPON (hidden)
    # OLED section of the front panel: rails, seat and window, to check the fit and the window position
    coupon = tbm.copy(base)
    tbm.booleanOperation(coupon, tbox(OLED_X0 - 3.0, -0.1, SHELF_Z1 - 1.0, OLED_X1 + 3.0, OLED_Y1 + 2.0, Z_IN1),
                         adsk.fusion.BooleanTypes.IntersectionBooleanType)
    cp_occ = new_comp(root, 'TinyAQ coupon OLED rails')
    add_base_bodies(cp_occ.component, [('OLED rail coupon', coupon)], 'OLED rail coupon')
    cp_occ.isLightBulbOn = False

    sen_step = os.path.join(steps_dir, 'PS_CD_SEN6x_D1.STEP')
    if os.path.exists(sen_step):
        ref_occ = new_comp(root, 'REF SEN66')
        im.importToTarget(im.createSTEPImportOptions(sen_step), ref_occ.component)
        ref_occ.component.occurrences.item(0).component.bRepBodies.item(0).opacity = 0.6
        # STEP: Xs = length, Ys = 0 rear .. 21.3 face, Zs = across  ->  -X, -Y, +Z (flipped 180 deg about Y)
        ref_occ.transform2 = matrix((SEN_XC, SEN_REAR_Y, SEN_ZC), (-1, 0, 0), (0, -1, 0), (0, 0, 1))
    if design.snapshots.hasPendingSnapshot:
        design.snapshots.add()
    app.activeViewport.fit()
    return doc


def export_prints(out_dir):
    """Write the printable parts + coupon (STL) and the whole assembly (STEP) of the active design."""
    app = adsk.core.Application.get()
    design = adsk.fusion.Design.cast(app.activeProduct)
    root = design.rootComponent
    os.makedirs(out_dir, exist_ok=True)
    em = design.exportManager
    written = []
    for occ_name, fname in (('TinyAQ Base:1', 'tinyaq_base.stl'), ('TinyAQ Cover:1', 'tinyaq_cover.stl'),
                            ('TinyAQ coupon OLED rails:1', 'tinyaq_coupon_oled_rails.stl')):
        body = root.occurrences.itemByName(occ_name).bRepBodies.item(0)
        path = os.path.join(out_dir, fname)
        opt = em.createSTLExportOptions(body, path)
        opt.meshRefinement = adsk.fusion.MeshRefinementSettings.MeshRefinementHigh
        opt.sendToPrintUtility = False
        em.execute(opt)
        written.append(path)
    path = os.path.join(out_dir, 'tinyaq_assembly.step')
    em.execute(em.createSTEPExportOptions(path, root))
    written.append(path)
    return written


def overrides_from_design(design):
    """Read TUNABLES back from a design's user parameters (values in mm / deg)."""
    out = {}
    if design is None:
        return out
    names = {n: unit for n, _, unit, _ in TUNABLES}
    for p in design.userParameters:
        if p.name in names:
            out[p.name] = math.degrees(p.value) if names[p.name] == 'deg' else p.value * 10.0
    return out

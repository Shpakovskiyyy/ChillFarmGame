"""Verify the straight draft's shaft in centimetres. Run in Blender."""
import sys
from pathlib import Path

import bpy
import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from blender_farm_tools import center_of, sections, vertices

LENGTH_CM = 150
BUTT_CM = -22
TIP_CM = 128
END_TOLERANCE_CM = .05
MAX_CENTER_ERROR_CM = .6
MAX_TRIANGLES = 3000
SLICE_STEP_CM = .125


def shaft_center(points, faces, z):
    groups = sections(points, faces, 2, z)
    if not groups:
        raise ValueError(f"No mesh section at Z={z:.3f} cm")
    # Prefer the loop that crosses the shaft axis; detached guide or reel
    # loops sit outside it.
    shaft = min(groups, key=lambda group: np.linalg.norm(center_of(group)[:2]))
    if 13 < z < 40:
        # The reel is welded on the -Y side. Fit the exposed half of the
        # shaft instead of including the reel in the section midpoint.
        section = np.concatenate(groups)
        exposed = section[(section[:, 1] >= 0) & (np.linalg.norm(section[:, :2], axis=1) < 3.8), :2]
        if len(exposed) >= 5:
            x, y = exposed.T
            design = np.column_stack((2 * x, 2 * y, np.ones(len(x))))
            return np.linalg.lstsq(design, x * x + y * y, rcond=None)[0][:2]
    return center_of(shaft)[:2]


def verify(folder):
    bpy.ops.wm.open_mainfile(filepath=str(folder / "out/SM_FishingRod.blend"))
    rod = bpy.data.objects["SM_FishingRod"]
    mesh = rod.data
    points = vertices(mesh)
    mesh.calc_loop_triangles()
    faces = np.array([tuple(triangle.vertices) for triangle in mesh.loop_triangles])
    butt, tip = points[:, 2].min(), points[:, 2].max()
    # Omit only the extreme end vertices where a section degenerates to a point.
    stations = np.arange(butt + .075, tip - .075, SLICE_STEP_CM)
    errors = np.array([np.linalg.norm(shaft_center(points, faces, z)) for z in stations])
    worst = errors.argmax()
    print(f"Rod: {len(faces)} triangles, butt {butt:.3f} cm, tip {tip:.3f} cm, "
          f"length {tip - butt:.3f} cm")
    print(f"Shaft: {len(stations)} sections, max center error {errors[worst]:.3f} cm "
          f"at Z={stations[worst]:.3f} cm, limit {MAX_CENTER_ERROR_CM:.2f} cm")
    if "--diagnose" in sys.argv:
        for i in np.argsort(errors)[-20:][::-1]:
            print(stations[i], shaft_center(points, faces, stations[i]))
        for z in range(-20, 128, 2):
            print(z, shaft_center(points, faces, z) if z != 0 else shaft_center(points, faces, .001))
    if (len(faces) > MAX_TRIANGLES
            or abs(tip - butt - LENGTH_CM) > END_TOLERANCE_CM
            or abs(butt - BUTT_CM) > END_TOLERANCE_CM
            or abs(tip - TIP_CM) > END_TOLERANCE_CM
            or errors[worst] > MAX_CENTER_ERROR_CM):
        raise SystemExit(1)


if __name__ == "__main__":
    verify(Path(sys.argv[sys.argv.index("--") + 1]).resolve())

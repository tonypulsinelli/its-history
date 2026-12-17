"""Test helper: the height of the BUILT street mesh (townmesh's triangles) at a point, so
tests measure placements against the geometry itself, not against the helper that placed them."""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import townmesh as tm  # noqa: E402

CELL = 5.0


class MeshTop:
    def __init__(self, gen=None, meshes=None, slots=None):
        """The built street mesh of gen, or the top faces of `meshes` (only `slots`, if given)."""
        meshes = meshes if meshes is not None else [tm.Builder(gen).run().streets_mesh]
        self.tris, self.grid = [], {}
        for slot, (pos, _, tris, _) in [it for m in meshes for it in m.slots.items()]:
            if slots and slot not in slots:
                continue
            for a, b, c in tris:
                A, B, C = pos[a], pos[b], pos[c]
                if abs((B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0])) < 1e-9:
                    continue  # vertical (curb faces, skirts)
                k = len(self.tris)
                self.tris.append((A, B, C, slot))
                xs, ys = (A[0], B[0], C[0]), (A[1], B[1], C[1])
                for i in range(int(math.floor(min(xs) / CELL)), int(math.floor(max(xs) / CELL)) + 1):
                    for j in range(int(math.floor(min(ys) / CELL)), int(math.floor(max(ys) / CELL)) + 1):
                        self.grid.setdefault((i, j), []).append(k)

    def top(self, p):
        """(z, slot) of the highest paving triangle over p (metres), or None."""
        best = None
        for k in self.grid.get((int(math.floor(p[0] / CELL)), int(math.floor(p[1] / CELL))), ()):
            A, B, C, slot = self.tris[k]
            d = (B[1] - C[1]) * (A[0] - C[0]) + (C[0] - B[0]) * (A[1] - C[1])
            l1 = ((B[1] - C[1]) * (p[0] - C[0]) + (C[0] - B[0]) * (p[1] - C[1])) / d
            l2 = ((C[1] - A[1]) * (p[0] - C[0]) + (A[0] - C[0]) * (p[1] - C[1])) / d
            l3 = 1 - l1 - l2
            if min(l1, l2, l3) >= -1e-9:
                z = l1 * A[2] + l2 * B[2] + l3 * C[2]
                if best is None or z > best[0]:
                    best = (z, slot)
        return best

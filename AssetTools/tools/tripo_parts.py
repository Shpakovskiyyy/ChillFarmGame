"""Module cuts and closed caps for the Tripo meshes."""
from collections import Counter

import bmesh
from mathutils import Vector

from farmer_parts import relax_rim


def separate_cuffs(body, space, bounds):
    """Open the narrow fused strip between the source turn-ups and close the two cut sides."""
    bm = bmesh.new()
    bm.from_mesh(body.data)
    uv = bm.loops.layers.uv.active
    closure = bm.faces.layers.int.new('ModuleClosure')
    low, high = (space.final((0, h, 0)).z for h in bounds)
    gap = .57
    for x in (-gap, gap):
        zone = [f for f in bm.faces if low < f.calc_center_median().z < high
                and min(v.co.x for v in f.verts) <= x <= max(v.co.x for v in f.verts)]
        geom = set(zone) | {e for f in zone for e in f.edges} | {v for f in zone for v in f.verts}
        if geom:
            bmesh.ops.bisect_plane(bm, geom=list(geom), dist=1e-5, plane_co=(x, 0, 0), plane_no=(1, 0, 0))
    strip = [f for f in bm.faces if low < f.calc_center_median().z < high
             and max(abs(v.co.x) for v in f.verts) <= gap + .001]
    if not strip:
        bm.free()
        return
    bmesh.ops.delete(bm, geom=strip, context='FACES')
    rim = [e for e in bm.edges if e.is_boundary and all(low < v.co.z < high for v in e.verts)]
    pin = {}
    for edge in rim:
        loop, = edge.link_loops
        pin[loop.vert] = loop[uv].uv.copy()
        pin[loop.link_loop_next.vert] = loop.link_loop_next[uv].uv.copy()
    fills = bmesh.ops.holes_fill(bm, edges=rim, sides=0)['faces']
    if {face.calc_center_median().x > 0 for face in fills} != {False, True} or any(e.is_boundary for e in rim):
        raise RuntimeError(f'{body.name}: could not close both cuff contacts ({len(fills)} caps)')
    for face in fills:
        face[closure] = 1
        coord = pin[face.verts[0]]
        for loop in face.loops:
            loop[uv].uv = coord
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bm.to_mesh(body.data)
    bm.free()
    body.data.update()
    print(f'CUFFS: separated {len(strip)} fused-strip faces and closed both cuffs with {len(fills)} caps')


def classify(body, space, recipe, settings, colours):
    neck = recipe.C['neck'][0]
    tilt = recipe.C.get('neck_tilt', 0.)
    waist, shoe = settings['waist'], settings['shoe']
    slots, mutable, coat = [], [], set()
    for face, (red, green, blue) in zip(body.data.polygons, colours):
        x, h = space.raw_xy(face.center)
        back = space.raw_back(face.center)
        front = -back
        arm = recipe.is_forearm(x, h)
        bun = settings.get('bun') and abs(x) < .24 and h > .07 and back > .123
        braid_zone = settings.get('braid') and -.277 < x < -.082 and -.048 < h < neck and front > .123
        braid = braid_zone and ((red < 164 and red > 1.16 * green and green > 1.22 * blue)
                               or (.126 < h < .205 and -.248 < x < -.103 and front > .182
                                   and red > 130 and blue < .77 * green))
        sash = settings.get('tassels')
        sash_zone = sash and waist - .43 < h < waist and front > .038 and .066 < abs(x) < .36 and not arm
        if settings.get('braid'):
            sash_zone = sash_zone and x < -.082 and h > -.43 and front > .155
        tassel = sash_zone and ((red - green > 18 and .62 < blue / max(green, 1) < 1.12 and red < 173)
                               if sash == 'red' else (green > .60 * red and red - blue > 63
                                                      and red > (173 if settings.get('braid') else 133)))
        apron_zone = settings.get('apron') and abs(h - waist) < .065 and not arm
        apron = apron_zone and red > 1.35 * green and blue < .60 * green
        if h + tilt * (front - .06) >= neck or bun or braid:
            slot = 'Head'
        elif arm or h >= waist or tassel or apron:
            slot = 'Torso'
        elif h < shoe:
            slot = 'Feet'
        else:
            slot = 'Legs'
        slots.append(slot)
        mutable.append(bool(braid_zone or sash_zone or apron_zone or bun))
        if tassel:
            coat.add(face.index)

    edges = {}
    vertex_faces = [[] for _ in body.data.vertices]
    for face in body.data.polygons:
        for i in face.vertices:
            vertex_faces[i].append(face.index)
        for edge in face.edge_keys:
            edges.setdefault(edge, []).append(face.index)
    paths = [[] for _ in slots]
    for pair in edges.values():
        for i in pair:
            paths[i].extend(j for j in pair if i != j)
    for _ in range(4):
        snapshot = slots.copy()
        for i, adjust in enumerate(mutable):
            if adjust and paths[i]:
                best, count = Counter(snapshot[j] for j in paths[i]).most_common(1)[0]
                if count >= 2:
                    slots[i] = best
    remaining = set(range(len(slots)))
    while remaining:
        start = remaining.pop()
        region = [start]
        border = Counter()
        for i in region:
            for j in paths[i]:
                if slots[j] != slots[start]:
                    border[slots[j]] += 1
                elif j in remaining:
                    remaining.remove(j)
                    region.append(j)
        if border and len(region) < 65:
            best = border.most_common(1)[0][0]
            for i in region:
                slots[i] = best
    regularize_junctions(slots, paths, vertex_faces)

    rigid = {'head': set(), 'pelvis': set()}
    for face, slot in zip(body.data.polygons, slots):
        _, h = space.raw_xy(face.center)
        if slot == 'Head' and not settings.get('braid'):
            rigid['head'].update(face.vertices)
        elif slot == 'Torso' and face.index in coat and h < waist:
            rigid['pelvis'].update(face.vertices)
    return slots, rigid


def regularize_junctions(slots, paths, vertex_faces):
    """Keep each slot's face fan contiguous at a shared rim vertex."""
    for _ in range(8):
        fixed = 0
        for fan in vertex_faces:
            if len({slots[i] for i in fan}) < 2:
                continue
            left = set(fan)
            by_slot = {}
            while left:
                start = left.pop()
                slot = slots[start]
                queue = [start]
                for i in queue:
                    same = {j for j in paths[i] if j in left and slots[j] == slot}
                    left.difference_update(same)
                    queue.extend(sorted(same))
                by_slot.setdefault(slot, []).append(queue)
            broken = [(slot, component) for slot, parts in by_slot.items() if len(parts) > 1
                      for component in sorted(parts, key=len)[:-1]]
            if not broken:
                continue
            slot, component = min(broken, key=lambda item: len(item[1]))
            others = Counter(slots[j] for i in component for j in paths[i] if j in fan and slots[j] != slot)
            if others:
                best = others.most_common(1)[0][0]
                for i in component:
                    slots[i] = best
                fixed += 1
        if not fixed:
            break


def make_fan(bm, rim, centre, uv, deform, closure, face_uv):
    """Use a recessed, UV-pinned cap with weights from the corresponding cut rim."""
    core = bm.verts.new(centre)
    for vertex in rim:
        for group, value in vertex[deform].items():
            core[deform][group] = core[deform].get(group, 0.) + value / len(rim)
    # The fan meets an inset ring rather than changing the imported surface outside the rim.
    for a, b in zip(rim, rim[1:] + rim[:1]):
        face = bm.faces.new((b, a, core))
        face[closure] = 1
        for loop in face.loops:
            loop[uv].uv = face_uv


def cap_parts(parts, space, settings):
    for slot, part in parts.items():
        bm = bmesh.new()
        bm.from_mesh(part.data)
        uv = bm.loops.layers.uv.active
        deform = bm.verts.layers.deform.active
        closure = bm.faces.layers.int.get('ModuleClosure') or bm.faces.layers.int.new('ModuleClosure')
        boundary = [edge for edge in bm.edges if edge.is_boundary]
        edge_uv = {}
        for edge in boundary:
            loop, = edge.link_loops
            edge_uv[edge] = dict(zip((loop.vert, loop.link_loop_next.vert),
                                     (loop[uv].uv.copy(), loop.link_loop_next[uv].uv.copy())))
        fills = bmesh.ops.holes_fill(bm, edges=boundary, sides=0)['faces']
        for face in fills:
            rim = list(face.verts)
            centre = sum((v.co for v in rim), Vector()) / len(rim)
            _, h = space.raw_xy(centre)
            neck = slot in {'Head', 'Torso'} and h > .21
            ankle = slot in {'Legs', 'Feet'} and abs(h - settings['shoe']) < .06
            candidates = [coords for edge in face.edges if (coords := edge_uv.get(edge))]
            pin = next(iter(candidates[len(candidates) // 2].values())) if candidates else Vector((.5, .5))
            if len(rim) <= 8:
                face[closure] = 1
                for loop in face.loops:
                    loop[uv].uv = pin
                continue
            if settings['smooth_rims'] and (neck or ankle):
                relax_rim(rim, amount=.30 if ankle else .23, passes=3)
                centre = sum((v.co for v in rim), Vector()) / len(rim)
            zigzag = max(v.co.z for v in rim) - min(v.co.z for v in rim) > 2.5
            top = slot == 'Feet' or (slot == 'Legs' and not ankle) or (slot == 'Torso' and neck)
            depth = -.70 if top else .70
            # A collar, braid, apron or tassel may form a non-planar loop. Its inner ring follows the rim.
            inner = []
            for v in rim:
                v_inner = bm.verts.new(centre.lerp(v.co, .88 if neck and not zigzag else .96)
                                       + Vector((0, 0, depth)))
                for group, value in v[deform].items():
                    v_inner[deform][group] = value
                inner.append(v_inner)
            bm.faces.remove(face)
            for i, a in enumerate(rim):
                j = (i + 1) % len(rim)
                b = rim[j]
                q = bm.faces.new((a, b, inner[j], inner[i]))
                q[closure] = 1
                coords = edge_uv.get(bm.edges.get((a, b)), {})
                ua, ub = coords.get(a, pin), coords.get(b, pin)
                for loop, corner in zip(q.loops, (ua, ub, ub, ua)):
                    loop[uv].uv = corner
            if zigzag:
                centre = sum((v.co for v in inner), Vector()) / len(inner)
                make_fan(bm, inner, centre, uv, deform, closure, pin)
            else:
                cap = bm.faces.new(inner)
                cap[closure] = 1
                for loop in cap.loops:
                    loop[uv].uv = pin
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
        bm.to_mesh(part.data)
        bm.free()
        part.data.update()


def face_outward(parts, existing_open_edges=None):
    """Correct winding and report zero-boundary, positive-volume body islands."""
    for slot, part in parts.items():
        bm = bmesh.new()
        bm.from_mesh(part.data)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
        left = set(bm.faces)
        volumes, open_edges, nonmanifold = [], 0, 0
        while left:
            region = [left.pop()]
            edges = set()
            for face in region:
                for edge in face.edges:
                    edges.add(edge)
                    for other in edge.link_faces:
                        if other in left:
                            left.remove(other)
                            region.append(other)
            volume = sum(a.co.dot(b.co.cross(c.co)) for a, b, c in
                         ((f.verts[0], f.verts[i], f.verts[i + 1]) for f in region for i in range(1, len(f.verts) - 1)))
            if volume < 0:
                bmesh.ops.reverse_faces(bm, faces=region)
            volumes.append(abs(volume) / 6)
            open_edges += sum(e.is_boundary for e in edges)
            nonmanifold += sum(not e.is_manifold for e in edges)
        bm.to_mesh(part.data)
        bm.free()
        print(f'OUTWARD {part.name}: {len(volumes)} shells, minimum {min(volumes):.4f} cm^3, '
              f'{open_edges} open edges, {nonmanifold} nonmanifold')
        allowed = (existing_open_edges or {}).get(slot, 0)
        if nonmanifold != open_edges or open_edges > allowed or min(volumes) < 1e-6:
            raise RuntimeError(f'{part.name}: open, nonmanifold or zero-volume shell')

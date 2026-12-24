"""Creates /Game/ChillFarmGame/Characters/Farmer/Animations/Stylized/A_Farmer_Fish: standing with a rod held out.

Made from A_Farmer_Idle, played slower: the right arm is solved to hold the rod forward and up, and dips a
little once per loop. The rod itself is attached in game (AMenuFarm). SK_Farmer has no finger bones.

    pwsh -NoProfile -File .claude/scripts/ue-import.ps1 -Script <full path of this file>
"""

import math
import traceback

import unreal

ROOT = "/Game/ChillFarmGame/Characters/Farmer/"
CLIPS = ROOT + "Animations/Stylized/"
SOURCE, TARGET = CLIPS + "A_Farmer_Idle", CLIPS + "A_Farmer_Fish"

FRAMES, SLOWER = 96, 3  # the idle is 32 frames long

# In the mesh's space: the farmer faces +Y, +X is their left. Centimetres and degrees.
HAND = unreal.Vector(-17.0, 25.0, 101.0)
ELBOW_WAY = unreal.Vector(-0.55, -0.5, -0.7)
ROD_PITCH, DIP_DEGREES, DIP_CM = 38.0, 2.5, 0.8

LIB, V = unreal.AnimationLibrary, unreal.Vector


def log(text):
    unreal.log_warning("[FishClip] " + text)


def inverse(q):
    return unreal.Quat(-q.x, -q.y, -q.z, q.w)


def swing(a, b):
    """The shortest turn from one direction to another."""
    a, b = a.normal(), b.normal()
    axis = a.cross(b)
    q = unreal.Quat(axis.x, axis.y, axis.z, 1.0 + a.dot(b))
    n = math.sqrt(q.x ** 2 + q.y ** 2 + q.z ** 2 + q.w ** 2)
    return unreal.Quat(q.x / n, q.y / n, q.z / n, q.w / n)


def solve_elbow(shoulder, hand, upper, lower):
    way = hand - shoulder
    reach = min(way.length(), (upper + lower) * 0.995)
    way = way.normal()
    along = (upper ** 2 - lower ** 2 + reach ** 2) / (2.0 * reach)
    out = (ELBOW_WAY - way * ELBOW_WAY.dot(way)).normal()
    elbow = shoulder + way * along + out * math.sqrt(max(0.0, upper ** 2 - along ** 2))
    return elbow, shoulder + way * reach


def hold_rod(world, parent, dip):
    """New local rotations of the right arm that hold the rod."""
    shoulder, elbow, hand = (world[b].translation for b in ("upperarm_r", "lowerarm_r", "hand_r"))
    new_elbow, new_hand = solve_elbow(shoulder, HAND + V(0.0, 0.0, -DIP_CM * dip),
                                      (elbow - shoulder).length(), (hand - elbow).length())
    upper = swing(elbow - shoulder, new_elbow - shoulder) * world["upperarm_r"].rotation
    lower = swing(hand - elbow, new_hand - new_elbow) * world["lowerarm_r"].rotation

    # The hand bone: fingers along -Y, thumb along -Z, palm to +X. The rod leaves the fist on the thumb's side.
    pitch = math.radians(ROD_PITCH - DIP_DEGREES * dip)
    rod = V(0.0, math.cos(pitch), math.sin(pitch))
    palm = unreal.MathLibrary.make_rot_from_xz(V(1.0, 0.0, 0.0), rod * -1.0).quaternion()
    return {"upperarm_r": inverse(world[parent["upperarm_r"]].rotation) * upper,
            "lowerarm_r": inverse(upper) * lower, "hand_r": inverse(lower) * palm}, new_hand


def run():
    assets = unreal.EditorAssetLibrary
    component = unreal.SkeletalMeshComponent()
    component.set_skeletal_mesh_asset(unreal.load_asset(ROOT + "SK_Farmer"))
    names = [str(component.get_bone_name(i)) for i in range(component.get_num_bones())]
    parent = {n: str(component.get_parent_bone(n)) for n in names}

    idle = unreal.load_asset(SOURCE)
    if assets.does_asset_exist(TARGET):
        clip = unreal.load_asset(TARGET)
    else:
        clip = assets.duplicate_asset(SOURCE, TARGET)

    tracks = {n: ([], [], []) for n in names}
    length = idle.get_play_length()
    for frame in range(FRAMES + 1):
        # Once through the idle, slowed; the last key is the first one again.
        poses = LIB.get_bone_poses_for_time(idle, names, length * (frame % FRAMES) / FRAMES, False)
        local, world = dict(zip(names, poses)), {}
        for n in names:
            world[n] = local[n] * world[parent[n]] if parent[n] in world else local[n]
        dip = 0.5 - 0.5 * math.cos(2.0 * math.pi * frame / FRAMES)
        turned, hand = hold_rod(world, parent, dip)
        if frame == 0:
            log("hand at %.1f %.1f %.1f, wanted %.1f %.1f %.1f" % (hand.x, hand.y, hand.z, HAND.x, HAND.y, HAND.z))
        for n in names:
            tracks[n][0].append(local[n].translation)
            tracks[n][1].append(turned.get(n, local[n].rotation))
            tracks[n][2].append(local[n].scale3d)

    controller = clip.controller
    controller.set_number_of_frames(unreal.FrameNumber(FRAMES))
    for n in names:
        if not controller.set_bone_track_keys(n, *tracks[n]):
            log("no track for %s" % n)

    check = LIB.get_bone_poses_for_frame(clip, names, 0, False)
    world = {}
    for n, p in zip(names, check):
        world[n] = p * world[parent[n]] if parent[n] in world else p
    r = world["hand_r"].rotation
    at, rod = world["hand_r"].translation, r.get_axis_z() * -1.0
    log("saved %s: %s, %.2f s, hand %.1f %.1f %.1f, rod along %.2f %.2f %.2f" % (
        TARGET, assets.save_asset(TARGET, only_if_is_dirty=False), clip.get_play_length(),
        at.x, at.y, at.z, rod.x, rod.y, rod.z))

    rod_mesh = unreal.load_asset("/Game/ChillFarmGame/Tools/SM_FishingRod")
    points = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(rod_mesh, 0, 0)[0]
    top = max(p.z for p in points)
    tip = [p for p in points if p.z > top - 1.0]
    low = [p for p in points if p.y > 8.0]
    log("rod tip %.1f %.1f %.1f; reel side y>8 spans z %.0f..%.0f" % (
        sum(p.x for p in tip) / len(tip), sum(p.y for p in tip) / len(tip), top,
        min([p.z for p in low], default=0), max([p.z for p in low], default=0)))


try:
    run()
except Exception:
    unreal.log_error(traceback.format_exc())

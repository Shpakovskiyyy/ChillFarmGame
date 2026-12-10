import bpy, math
from mathutils import Matrix, Vector
S = "W:/Dev/_session_scripts/s/900532986560/scratchpad/palmr"
for n in ("YoungFarmer", "GirlFarmer", "BeardedFarmer"):
    for label, root in (("before", "W:/Dev/Hunyuan3D-2/backups/20261205c/ue"), ("after", "W:/Dev/Hunyuan3D-2/outputs/ue")):
        bpy.ops.wm.open_mainfile(filepath=f"{root}/{n}/{n}.blend")
        sc = bpy.context.scene
        for o in sc.objects: o.hide_render = not o.name.startswith(f"SK_{n}_")
        t = sc.objects[f"SK_{n}_Torso"]; arm = t.find_armature()
        if arm.animation_data: arm.animation_data.action = None
        for b in arm.pose.bones: b.matrix_basis.identity()
        bpy.context.view_layer.update()
        for bone, side, angle in (("upperarm", "l", 45), ("upperarm", "r", -45), ("thigh", "l", -35), ("thigh", "r", 35)):
            pb = arm.pose.bones[f"{bone}_{side}"]; h = pb.bone.head_local
            pb.matrix = Matrix.Translation(h) @ Matrix.Rotation(math.radians(angle), 4, "X") @ Matrix.Translation(-h) @ pb.bone.matrix_local
            bpy.context.view_layer.update()
        sc.render.engine = "BLENDER_WORKBENCH"
        sh = sc.display.shading; sh.light, sh.color_type = "STUDIO", "TEXTURE"
        sc.view_settings.view_transform = "Standard"
        cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(cam); sc.camera = cam; cam.data.type = "ORTHO"
        z = arm.data.bones["pelvis"].head_local.z
        views = {"left": ((0, 0, z + 20), (1, -.55, .05), 85), "right": ((0, 0, z + 20), (-1, -.55, .05), 85),
                 "back": ((0, 0, z + 20), (.35, 1, .1), 85), "cuffs": ((0, 0, 27), (0, -1, -.15), 42), "cuffsback": ((0, 0, 27), (.1, 1, .05), 42)}
        for key, (tg, d, size) in views.items():
            d = Vector(d).normalized(); cam.location = Vector(tg) + d * 300
            cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler(); cam.data.ortho_scale, cam.data.clip_end = size, 1000
            sc.render.resolution_x = sc.render.resolution_y = 600
            sc.render.filepath = f"{S}/p_{n}_{label}_{key}.png"; bpy.ops.render.render(write_still=True)

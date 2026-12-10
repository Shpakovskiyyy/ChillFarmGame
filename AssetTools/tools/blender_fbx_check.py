import sys, bpy
for path in sys.argv[sys.argv.index('--') + 1:]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    print('CHECK', path)
    for o in bpy.context.scene.objects:
        line = f'  {o.type:8} {o.name:14} dims(m)={tuple(round(d, 3) for d in o.dimensions)}'
        if o.type == 'MESH':
            line += f' tris={sum(len(p.vertices) - 2 for p in o.data.polygons)} mats={[m.name for m in o.data.materials]}'
            line += f' groups={[g.name for g in o.vertex_groups]}'
        if o.type == 'ARMATURE':
            line += f' bones={[b.name for b in o.data.bones]}'
            ad = o.animation_data
            if ad and ad.action:
                line += f' action={ad.action.name} frames={tuple(ad.action.frame_range)}'
        print(line)
    imgs = [(i.name, tuple(i.size), bool(i.packed_file) or bool(i.filepath)) for i in bpy.data.images]
    print('  images', imgs)

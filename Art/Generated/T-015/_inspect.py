import bpy,bmesh,sys
m=sys.argv[sys.argv.index('--')+1]
bpy.ops.wm.open_mainfile(filepath=bpy.path.abspath('//out/'+m+'/'+m+'.blend'))
for slot in ('Head','Torso','Legs','Feet'):
    obj=bpy.data.objects[f'SK_{m}_{slot}']
    bm=bmesh.new();bm.from_mesh(obj.data)
    edges={e for e in bm.edges if e.is_boundary}
    print(slot, 'open edges',len(edges))
    while edges:
        seed=edges.pop()
        chain=[seed]
        for e in chain:
            for v in e.verts:
                other=[f for f in v.link_edges if f in edges]
                edges.difference_update(other);chain.extend(other)
        if chain:
            verts={v for e in chain for v in e.verts}
            print(len(chain),[(round(min(v.co[i] for v in verts),2),round(max(v.co[i] for v in verts),2)) for i in range(3)])
    bm.free()


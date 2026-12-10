"""Multi-view (2mv) image -> textured .glb, tuned for 8 GB VRAM.
<view_dir> holds front.png plus any of back.png / left.png / right.png (RGBA cutouts, e.g. from split_sheet.py).
Usage: python run_mv.py <view_dir> [--name NAME] [--faces N] [--steps N] [--octree N] [--shape-only] [--full]"""
import argparse, gc, os, time
import torch
from PIL import Image
from hy3dgen.shapegen import Hunyuan3DDiTFlowMatchingPipeline, FloaterRemover, DegenerateFaceRemover, FaceReducer
from hy3dgen.texgen import Hunyuan3DPaintPipeline

ap = argparse.ArgumentParser()
ap.add_argument('view_dir')
ap.add_argument('--name')
ap.add_argument('--faces', type=int, default=40000)
ap.add_argument('--full', action='store_true', help='non-turbo shape model (slower, sometimes cleaner)')
ap.add_argument('--steps', type=int)
ap.add_argument('--octree', type=int, default=380)
ap.add_argument('--shape-only', action='store_true')
ap.add_argument('--seed', type=int, default=12345)
a = ap.parse_args()

name = a.name or os.path.basename(os.path.normpath(a.view_dir))
views = {k: Image.open(os.path.join(a.view_dir, f'{k}.png')).convert('RGBA')
         for k in ('front', 'left', 'back', 'right') if os.path.exists(os.path.join(a.view_dir, f'{k}.png'))}
print('views:', ', '.join(views))
os.makedirs('outputs', exist_ok=True)

# --- shape ---
t = time.time()
sub = 'hunyuan3d-dit-v2-mv' if a.full else 'hunyuan3d-dit-v2-mv-turbo'
shape = Hunyuan3DDiTFlowMatchingPipeline.from_pretrained('tencent/Hunyuan3D-2mv', subfolder=sub,
                                                         variant='fp16', device='cuda')
if not a.full:
    shape.enable_flashvdm(topk_mode='merge')
mesh = shape(image=views, num_inference_steps=a.steps or (50 if a.full else 5), octree_resolution=a.octree,
             num_chunks=20000, generator=torch.manual_seed(a.seed), output_type='trimesh')[0]
mesh = FloaterRemover()(mesh)
mesh = DegenerateFaceRemover()(mesh)
mesh = FaceReducer()(mesh, max_facenum=a.faces)
mesh.export(f'outputs/{name}_shape.glb')
print(f'shape: {time.time() - t:.1f}s, {len(mesh.faces)} faces -> outputs/{name}_shape.glb')

del shape
gc.collect(); torch.cuda.empty_cache()

if a.shape_only:
    raise SystemExit

# --- texture: all views are passed as reference images ---
t = time.time()
paint = Hunyuan3DPaintPipeline.from_pretrained('tencent/Hunyuan3D-2', subfolder='hunyuan3d-paint-v2-0-turbo')
paint.enable_model_cpu_offload()
mesh = paint(mesh, image=list(views.values()))
mesh.export(f'outputs/{name}_textured.glb')
print(f'texture: {time.time() - t:.1f}s -> outputs/{name}_textured.glb')

"""Image -> textured .glb, tuned for 8 GB VRAM.
Usage: python run_full.py [image] [--faces N] [--shape-model 2mini|2|2mv] [--paint full|turbo]"""
import argparse, gc, os, time
import torch
from PIL import Image
from hy3dgen.rembg import BackgroundRemover
from hy3dgen.shapegen import Hunyuan3DDiTFlowMatchingPipeline, FloaterRemover, DegenerateFaceRemover, FaceReducer
from hy3dgen.texgen import Hunyuan3DPaintPipeline

SHAPE_MODELS = {
    '2': ('tencent/Hunyuan3D-2', 'hunyuan3d-dit-v2-0-turbo'),
    '2mini': ('tencent/Hunyuan3D-2mini', 'hunyuan3d-dit-v2-mini-turbo'),
}

ap = argparse.ArgumentParser()
ap.add_argument('image', nargs='?', default='assets/demo.png')
ap.add_argument('--faces', type=int, default=40000)
ap.add_argument('--shape-model', choices=SHAPE_MODELS, default='2')
ap.add_argument('--paint', choices=['turbo', 'full'], default='turbo')
ap.add_argument('--seed', type=int, default=12345)
a = ap.parse_args()

name = os.path.splitext(os.path.basename(a.image))[0]
os.makedirs('outputs', exist_ok=True)

image = Image.open(a.image).convert('RGBA')
if image.getextrema()[3][0] == 255:  # no transparency -> remove background
    image = BackgroundRemover()(image)

# --- shape ---
t = time.time()
repo, sub = SHAPE_MODELS[a.shape_model]
shape = Hunyuan3DDiTFlowMatchingPipeline.from_pretrained(repo, subfolder=sub, use_safetensors=False, device='cuda')
shape.enable_flashvdm(topk_mode='merge')
mesh = shape(image=image, num_inference_steps=5, octree_resolution=380, num_chunks=20000,
             generator=torch.manual_seed(a.seed), output_type='trimesh')[0]
mesh = FloaterRemover()(mesh)
mesh = DegenerateFaceRemover()(mesh)
mesh = FaceReducer()(mesh, max_facenum=a.faces)
mesh.export(f'outputs/{name}_shape.glb')
print(f'shape: {time.time() - t:.1f}s, {len(mesh.faces)} faces -> outputs/{name}_shape.glb')

del shape  # free VRAM for the paint models
gc.collect(); torch.cuda.empty_cache()

# --- texture ---
t = time.time()
torch.cuda.reset_peak_memory_stats()
paint = Hunyuan3DPaintPipeline.from_pretrained(
    'tencent/Hunyuan3D-2', subfolder='hunyuan3d-paint-v2-0-turbo' if a.paint == 'turbo' else 'hunyuan3d-paint-v2-0')
paint.enable_model_cpu_offload()
mesh = paint(mesh, image=image)
mesh.export(f'outputs/{name}_textured.glb')
print(f'texture: {time.time() - t:.1f}s, peak VRAM {torch.cuda.max_memory_allocated() / 2**30:.2f} GB '
      f'-> outputs/{name}_textured.glb')

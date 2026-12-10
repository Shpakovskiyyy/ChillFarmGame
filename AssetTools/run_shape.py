"""Shape-only test: image -> untextured .glb. Usage: python run_shape.py <hf_repo> <subfolder> [image] [--flashvdm]"""
import os, sys, time
import torch
from PIL import Image
from hy3dgen.rembg import BackgroundRemover
from hy3dgen.shapegen import Hunyuan3DDiTFlowMatchingPipeline

repo, sub = sys.argv[1], sys.argv[2]
args = [a for a in sys.argv[3:] if not a.startswith('--')]
img_path = args[0] if args else 'assets/demo.png'

t = time.time()
pipe = Hunyuan3DDiTFlowMatchingPipeline.from_pretrained(repo, subfolder=sub, use_safetensors=False, device='cuda')
if '--flashvdm' in sys.argv:
    pipe.enable_flashvdm(topk_mode='merge')
print(f'loaded in {time.time() - t:.1f}s')

image = Image.open(img_path).convert('RGBA')
if image.getextrema()[3][0] == 255:  # no transparency -> remove background
    image = BackgroundRemover()(image)

torch.cuda.reset_peak_memory_stats()
t = time.time()
steps = 5 if 'turbo' in sub else 30
mesh = pipe(image=image, num_inference_steps=steps, octree_resolution=380, num_chunks=20000,
            generator=torch.manual_seed(12345), output_type='trimesh')[0]
print(f'generated in {time.time() - t:.1f}s, peak VRAM {torch.cuda.max_memory_allocated() / 2**30:.2f} GB, '
      f'{len(mesh.vertices)} verts / {len(mesh.faces)} faces')

os.makedirs('outputs', exist_ok=True)
out = f'outputs/{os.path.splitext(os.path.basename(img_path))[0]}_{sub}.glb'
mesh.export(out)
print('saved', out)

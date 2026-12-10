# Starts the Hunyuan3D-2 web UI at http://127.0.0.1:7860, tuned for an 8 GB GPU.
# (8080, the app's own default, is taken by Jenkins on this PC.)
#   .\Start-Hunyuan3D.ps1                 # 2.0 turbo shape + turbo texture (default)
#   .\Start-Hunyuan3D.ps1 -Shape mini     # smaller 2mini shape model, more VRAM left for texturing
#   .\Start-Hunyuan3D.ps1 -Shape mv       # multi-view: give front/back/left/right images
#   .\Start-Hunyuan3D.ps1 -NoTexture      # shapes only
param(
    [ValidateSet('2', 'mini', 'mv')] [string] $Shape = '2',
    [switch] $NoTexture,
    [int] $Port = 7860
)

$root = $PSScriptRoot
$env:HY3DGEN_MODELS = "$root\models"
$env:HF_HOME = "$root\hf_cache"
$env:U2NET_HOME = "$root\models\u2net"
$env:HF_HUB_DISABLE_SYMLINKS_WARNING = '1'
$env:PYTHONUTF8 = '1'

$models = @{
    '2'    = @('tencent/Hunyuan3D-2',     'hunyuan3d-dit-v2-0-turbo')
    'mini' = @('tencent/Hunyuan3D-2mini', 'hunyuan3d-dit-v2-mini-turbo')
    'mv'   = @('tencent/Hunyuan3D-2mv',   'hunyuan3d-dit-v2-mv-turbo')
}
$repo, $sub = $models[$Shape]

$argsList = @('gradio_app.py', '--model_path', $repo, '--subfolder', $sub,
    '--texgen_model_path', 'tencent/Hunyuan3D-2', '--low_vram_mode', '--enable_flashvdm',
    '--host', '127.0.0.1', '--port', $Port)
if ($NoTexture) { $argsList += '--disable_tex' }

Push-Location $root
try { & "$root\.venv\Scripts\python.exe" @argsList }
finally { Pop-Location }

"""Cleans up every downloaded model of a manifest with the prop mode, skipping what is already done.

  python tools/prop_batch.py manifests/<batch>.json [--force]

Reads <glb>/<name>/<name>.glb, writes through blender_prep.py prop, and ends with one line per asset.
"""
import json, os, subprocess, sys

BLENDER = 'W:/Dev/Blender/blender.exe'
PREP = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'blender_prep.py')


def main():
    with open(sys.argv[1], encoding='utf-8') as f:
        manifest = json.load(f)
    force = '--force' in sys.argv
    failed = 0
    for asset in manifest['assets']:
        name, category = asset['name'], asset['category']
        src = f"{manifest['glb']}/{name}/{name}.glb"
        if not os.path.exists(src):
            print(f'{name}: no GLB yet')
            continue
        if category is None:
            print(f'{name}: kept raw')
            continue
        report = f"{manifest['out']}/{category}/SM_{name}.json"
        if os.path.exists(report) and not force:
            print(f'{name}: already done')
            continue
        command = [BLENDER, '-b', '--python-exit-code', '1', '-P', PREP, '--', 'prop', src, manifest['out'],
                   category, name, '--fitted', '1']
        for key in ('height', 'footprint', 'tris'):
            if key in asset:
                command += [f'--{key}', str(asset[key])]
        run = subprocess.run(command, capture_output=True, text=True, errors='replace')
        if run.returncode or not os.path.exists(report):
            failed += 1
            print(f'{name}: FAILED\n' + '\n'.join((run.stdout + run.stderr).splitlines()[-8:]))
            continue
        with open(report, encoding='utf-8') as f:
            done = json.load(f)
        print(f"{name}: {done['triangles']} triangles, {' x '.join(f'{v / 100:.1f}' for v in done['size_cm'])} m")
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()

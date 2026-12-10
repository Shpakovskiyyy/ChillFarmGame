"""Preflight for the incomplete T-005 draft; never certify missing assets."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent
required = [ROOT / 'sockets.json', ROOT / 'tools.json']
for ident, name in [('boy', 'Boy'), ('girl', 'Girl'), ('bearded', 'Bearded')]:
    required.append(ROOT / 'specs' / 'characters' / (ident + '.json'))
    for stem in ('SK_' + name, 'SM_Hat_' + name):
        for suffix in ('.blend', '.fbx'):
            required.append(ROOT / 'out' / 'characters' / ident / (stem + suffix))
for ident, name in [('fishing_rod', 'FishingRod'), ('axe', 'Axe'), ('hoe', 'Hoe'), ('pickaxe', 'Pickaxe'), ('watering_can', 'WateringCan'), ('harvest_basket', 'HarvestBasket'), ('seed_bag', 'SeedBag')]:
    required.append(ROOT / 'specs' / 'tools' / (ident + '.json'))
    for suffix in ('.blend', '.fbx'):
        required.append(ROOT / 'out' / 'tools' / ('SM_Tool_' + name + suffix))
missing = [str(p.relative_to(ROOT)) for p in required if not p.is_file()]
if missing:
    print('T-005 incomplete; missing required files:\n  ' + '\n  '.join(missing))
    sys.exit(1)
# The detailed geometry, rig, FBX and clearance checks remain to be implemented.
print('T-005 checker incomplete: geometry, rig, FBX and clearance assertions are not implemented')
sys.exit(1)

import json, pathlib
from PIL import Image
R = pathlib.Path("Art/Generated/T-011")
for p in R.rglob("*.py"):
    assert "_codex_pylib" not in p.read_text(encoding="utf-8"), ("hardcoded library path", p.name)
raws = list((R / "source").glob("*.png"))
assert 3 <= len(raws) <= 10, ("source images", len(raws))
for n in ("source/fisher_nohat_raw.png", "source/beekeeper_nohat_raw.png", "source/carpenter_nohat_raw.png", "qa/edges.png", "qa/compare.png", "prompts.md"):
    assert (R / n).is_file(), ("missing", n)
json.loads((R / "layout.json").read_text(encoding="utf-8"))
for who in ("fisher_nohat", "beekeeper_nohat", "carpenter_nohat"):
    assert Image.open(R / ("sheets/%s.png" % who)).size == (1792, 1024), ("sheet size", who)
    hs = []
    for view in ("front", "side", "back"):
        key = who + "_" + view
        im = Image.open(R / ("cutouts/%s.png" % key))
        assert im.mode == "RGBA" and im.size == (1024, 1024), (key, im.mode, im.size)
        a = im.getchannel("A")
        b = a.point(lambda v: 255 if v >= 128 else 0).getbbox()
        assert b, (key, "empty")
        faint = a.point(lambda v: 255 if v > 8 else 0).getbbox()
        assert faint[0] > 0 and faint[1] > 0 and faint[2] < 1024 and faint[3] < 1024, (key, "background not keyed", faint)
        assert all(abs(x - y) <= 6 for x, y in zip(b, faint)), (key, "stray faint pixels", b, faint)
        spill = sum(1 for r, g, bl, al in im.getdata() if al > 8 and min(r, bl) - g > 45)
        assert spill <= 40, (key, "magenta pixels", spill)
        assert abs((b[0] + b[2]) / 2 - 512) <= 3, (key, "not centred", b)
        assert abs(b[3] - 960) <= 1, (key, "baseline", b)
        hs.append(b[3] - b[1])
    assert max(hs) - min(hs) <= 2 and 729 <= min(hs) and max(hs) <= 791, (who, "heights", hs)
    print(who, "ok", hs)

import pathlib
from PIL import Image

R = pathlib.Path("Art/Generated/T-017")
for s in "ab":
    assert Image.open(R / f"sheets/hand_{s}.png").size == (1792, 1024), ("sheet size", s)
    heights = []
    for view in ("front", "left", "back"):
        key = f"{s}/{view}"
        im = Image.open(R / f"cutouts/{key}.png")
        assert im.mode == "RGBA" and im.size == (1024, 1024), (key, im.mode, im.size)
        box = im.getchannel("A").point(lambda v: 255 if v >= 128 else 0).getbbox()
        assert box and box[0] > 0 and box[1] > 0 and box[2] < 1024, (key, "empty or cropped", box)
        spill = sum(1 for r, g, b, a in im.getdata() if a > 8 and min(r, b) - g > 45)
        assert spill <= 40, (key, "magenta pixels", spill)
        assert abs((box[0] + box[2]) / 2 - 512) <= 3, (key, "not centred", box)
        assert abs(box[3] - 960) <= 1, (key, "baseline", box)
        heights.append(box[3] - box[1])
    assert max(heights) - min(heights) <= 8 and 798 <= min(heights) and max(heights) <= 852, (s, "heights", heights)
    print(s, "ok", heights)

"""Assemble the rest and opposite-swing renders into three 2048 px RGB comparison sheets."""

import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont, ImageOps


ROOT = Path(__file__).resolve().parent
NAMES = {
    "BeardedFarmer": "Bearded Farmer",
    "GirlFarmer": "Girl Farmer",
    "YoungFarmer": "Young Farmer",
}
VIEWS = {"front": "Front", "side": "Side", "back": "Back", "l": "Left underarm", "r": "Right underarm"}
POSES = {
    "rest": "Arms at rest",
    "swing_a": "Left back / right forward",
    "swing_b": "Left forward / right back",
}
SIZE = 2048
MARGIN = 40
GAP = 12
CONTENT = SIZE - 2 * MARGIN


def tile(name, version, pose, view, width, height, crop):
    with Image.open(ROOT / "renders" / f"{name}_{version}_{pose}_{view}.png") as render:
        rgb = render.convert("RGB")
        if crop:
            return ImageOps.fit(rgb, (width, height), Image.Resampling.LANCZOS)
        return ImageOps.pad(rgb, (width, height), Image.Resampling.LANCZOS, rgb.getpixel((0, 0)))


def font(size, bold=False):
    family = "segoeuib.ttf" if bold else "segoeui.ttf"
    location = Path("C:/Windows/Fonts") / family
    return ImageFont.truetype(str(location), size) if location.is_file() else ImageFont.load_default(size)


def sheet(name):
    canvas = Image.new("RGB", (SIZE, SIZE), "#1b2027")
    draw = ImageDraw.Draw(canvas)
    title, column, label = font(47, True), font(26, True), font(22)
    draw.text((MARGIN, 22), NAMES[name], font=title, fill="#f3f5f7")
    draw.text((SIZE - MARGIN, 43), "50° upper-arm swings", font=label, fill="#bdc7d2", anchor="ra")
    width = (CONTENT - (len(VIEWS) - 1) * GAP) // len(VIEWS)
    for i, label_text in enumerate(VIEWS.values()):
        x = MARGIN + i * (width + GAP)
        draw.text((x, 97), label_text, font=column, fill="#e1e6ec")
    y = 134
    for version, stage, accent in (("before", "SCAN BASELINE", "#bdc7d2"), ("after", "ROUND 2", "#a9e3ca")):
        for pose, caption in POSES.items():
            draw.text((MARGIN, y), stage, font=label, fill=accent)
            draw.text((MARGIN + 182, y), caption, font=label, fill="#e1e6ec")
            for i, view in enumerate(VIEWS):
                x = MARGIN + i * (width + GAP)
                canvas.paste(tile(name, version, pose, view, width, 133, view in ("l", "r")), (x, y + 29))
            y += 167
    y += 14
    columns = (("before", "cuff_l", "Left cuff · Baseline"), ("after", "cuff_l", "Left cuff · Round 2"),
               ("before", "cuff_r", "Right cuff · Baseline"), ("after", "cuff_r", "Right cuff · Round 2"))
    has_knot = name == "YoungFarmer"
    width = (CONTENT - (len(columns) + has_knot - 1) * GAP) // (len(columns) + has_knot)
    for i, (_, _, heading) in enumerate(columns):
        draw.text((MARGIN + i * (width + GAP), y), heading, font=column, fill="#e1e6ec")
    if has_knot:
        draw.text((MARGIN + 4 * (width + GAP), y), "Right sash knot", font=column, fill="#e1e6ec")
    y += 42
    for pose, caption in POSES.items():
        draw.text((MARGIN, y), caption, font=label, fill="#e1e6ec")
        for i, (version, view, _) in enumerate(columns):
            x = MARGIN + i * (width + GAP)
            canvas.paste(tile(name, version, pose, view, width, 237, False), (x, y + 28))
        if has_knot:
            x = MARGIN + 4 * (width + GAP)
            half = (width - GAP) // 2
            for i, (version, caption) in enumerate((("before", "Scan baseline"), ("after", "Round 2"))):
                left = x + i * (half + GAP)
                draw.text((left, y), caption, font=label, fill="#e1e6ec")
                canvas.paste(tile(name, version, pose, "knot_r", half, 237, False), (left, y + 28))
        y += 271
    canvas.save(ROOT / "sheets" / f"{name}.png")


if __name__ == "__main__":
    for name in sys.argv[1:] or NAMES:
        sheet(name)

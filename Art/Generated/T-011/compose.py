import json
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont


ROOT = Path(__file__).resolve().parent
CHARACTERS = ("fisher", "beekeeper", "carpenter")
VIEWS = ("front", "side", "back")
HEIGHT = 760
BASELINE = 960
PAPER = "#EEEAE0"
INK = "#3E2B1B"
LINE = "#D2AF86"
QA_BG = "#202830"


def font(size):
    path = Path("C:/Windows/Fonts/constanb.ttf")
    return ImageFont.truetype(str(path), size) if path.exists() else ImageFont.load_default(size)


def trim(image):
    bounds = image.getchannel("A").getbbox()
    if not bounds:
        raise ValueError("Empty silhouette")
    return image.crop(bounds)


def foreground(image):
    mask = Image.new("L", image.size)
    mask.putdata([255 if min(r, b) - g < 35 else 0 for r, g, b in image.get_flattened_data()])
    return mask


def split_views(raw):
    occupied = foreground(raw).getprojection()[0]
    starts = [x for x, occupied_column in enumerate(occupied)
              if occupied_column and (x == 0 or not occupied[x - 1])]
    ends = [x + 1 for x, occupied_column in enumerate(occupied)
            if occupied_column and (x == raw.width - 1 or not occupied[x + 1])]
    # Each figure has a continuous horizontal projection. Ignore tiny stray islands.
    figures = [(left, right) for left, right in zip(starts, ends)
               if right - left >= raw.width // 30]
    if len(figures) != len(VIEWS):
        raise ValueError(f"Expected three separated figures, found {figures}")
    gutters = [(left[1] + right[0]) // 2 for left, right in zip(figures, figures[1:])]
    cuts = [0, *gutters, raw.width]
    return [raw.crop((left, 0, right, raw.height)) for left, right in zip(cuts, cuts[1:])]


def keyed(image):
    mask = foreground(image)
    # T-007's edge cleanup replaces contaminated RGB from the clean interior.
    core = mask.filter(ImageFilter.MinFilter(5))
    rgb = image.copy()
    for _ in range(4):
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1)):
            shifted = ImageChops.offset(core, dx, dy)
            use = ImageChops.subtract(shifted, core)
            rgb.paste(ImageChops.offset(rgb, dx, dy), (0, 0), use)
            core = ImageChops.lighter(core, shifted)
    alpha = mask.filter(ImageFilter.MinFilter(3)).filter(ImageFilter.GaussianBlur(0.55))
    rgb.putalpha(alpha.point(lambda a: 0 if a < 20 else a))
    return trim(rgb)


def resize_h(image, height):
    return image.resize((round(image.width * height / image.height), height), Image.Resampling.LANCZOS)


def make_cutout(part):
    part = resize_h(part, HEIGHT)
    # Keep the actual alpha bbox and the solid silhouette in close agreement.
    part.putalpha(part.getchannel("A").point(lambda a: 0 if a < 64 else a))
    part = trim(part)
    if part.height != HEIGHT:
        part = resize_h(part, HEIGHT)
    canvas = Image.new("RGBA", (1024, 1024))
    canvas.alpha_composite(part, ((1024 - part.width) // 2, BASELINE - HEIGHT))
    return canvas


def draw_sheet(who, cuts):
    sheet = Image.new("RGB", (1792, 1024), PAPER)
    draw = ImageDraw.Draw(sheet)
    draw.text((896, 30), f"{who.upper()} | NO HAT", font=font(36), fill=INK, anchor="mt")
    ground = 930
    draw.line((0, ground, sheet.width, ground), fill=LINE, width=2)
    # Use one scale for the entire sheet, even when the arms span a column.
    common_height = min(800, 540 * HEIGHT // max(cut.width for cut in cuts))
    for index, (view, cut) in enumerate(zip(VIEWS, cuts)):
        part = resize_h(cut, common_height)
        center = round((index + 0.5) * sheet.width / 3)
        sheet.paste(part, (center - part.width // 2, ground - part.height), part)
        draw.text((center, 950), view.upper(), font=font(25), fill=INK, anchor="mt")
    sheet.save(ROOT / "sheets" / f"{who}_nohat.png")


def detail_centers(part, view):
    alpha = part.getchannel("A")
    # In frontal views the outermost skin in the hand band identifies each hand.
    ymin, ymax = round(part.height * 0.48), round(part.height * 0.72)
    band = part.crop((0, ymin, part.width, ymax))
    skin = Image.new("L", band.size)
    skin.putdata([255 if a >= 128 and r > 165 and 15 < r - g < 100 and g - b > 24 else 0
                  for r, g, b, a in band.get_flattened_data()])
    skin_bounds = skin.getbbox() or alpha.crop((0, ymin, part.width, ymax)).getbbox()
    left, top, right, bottom = skin_bounds
    hair = (part.width // 2, 24)
    if view == "side":
        return [hair, ((left + right) // 2, ymin + (top + bottom) // 2)]
    hands = []
    for x0, x1 in ((left, left + 55), (right - 55, right)):
        box = skin.crop((x0, 0, x1, skin.height)).getbbox()
        y = (box[1] + box[3]) // 2 if box else (top + bottom) // 2
        hands.append(((x0 + x1) // 2, ymin + y))
    return [hair, *hands]


def draw_edges(parts):
    tile_width, tile_height = 820, 650
    qa = Image.new("RGB", (tile_width * 3, tile_height * 3), QA_BG)
    draw = ImageDraw.Draw(qa)
    for row, who in enumerate(CHARACTERS):
        for col, view in enumerate(VIEWS):
            part = parts[who, view]
            x, y = col * tile_width, row * tile_height
            draw.text((x + tile_width // 2, y + 12), f"{who.upper()} / {view.upper()}",
                      fill="white", font=font(23), anchor="mt")
            preview = resize_h(part, 320)
            qa.paste(preview, (x + (tile_width - preview.width) // 2, y + 48), preview)
            centers = detail_centers(part, view)
            for index, (cx, cy) in enumerate(centers):
                detail = part.crop((cx - 33, cy - 33, cx + 33, cy + 33))
                detail = detail.resize((264, 264), Image.Resampling.NEAREST)
                left = x + (tile_width - 272 * len(centers)) // 2 + 272 * index
                qa.paste(detail, (left, y + 378), detail)
    qa.save(ROOT / "qa" / "edges.png")


def draw_compare(parts):
    # Measured neckline rows on the trimmed T-004 references and as fractions
    # of each new silhouette. Normalize neckline to sole to exclude headwear.
    ref_necks = ((274, 273, 278), (298, 286, 286), (253, 245, 237))
    new_necks = ((0.310, 0.324, 0.316), (0.292, 0.285, 0.290), (0.304, 0.303, 0.305))
    qa = Image.new("RGB", (1800, 1500), PAPER)
    draw = ImageDraw.Draw(qa)
    ref_root = ROOT.parent / "T-004" / "cutouts"
    for row, who in enumerate(CHARACTERS):
        ground = row * 500 + 450
        draw.line((0, ground, qa.width, ground), fill=LINE, width=2)
        for col, view in enumerate(VIEWS):
            with Image.open(ref_root / f"{who}_{view}.png") as file:
                ref = trim(file.convert("RGBA"))
            new = parts[who, view]
            necks = (ref_necks[row][col], round(new_necks[row][col] * new.height))
            for index, (part, neck) in enumerate(zip((ref, new), necks)):
                part = resize_h(part, round(246 * part.height / (part.height - neck)))
                center = col * 600 + 150 + 300 * index
                qa.paste(part, (center - part.width // 2, ground - part.height), part)
            draw.text((col * 600 + 300, ground + 12), f"{who} {view}   T-004 / new",
                      fill=INK, font=font(22), anchor="mt")
    qa.save(ROOT / "qa" / "compare.png")


def main():
    for directory in ("cutouts", "sheets", "qa"):
        (ROOT / directory).mkdir(exist_ok=True)
    layout = {"heights": {}, "bounding_boxes": {}}
    parts = {}
    for who in CHARACTERS:
        key = f"{who}_nohat"
        with Image.open(ROOT / "source" / f"{key}_raw.png") as file:
            raw = file.convert("RGB")
        layout["heights"][key] = HEIGHT
        for view, region in zip(VIEWS, split_views(raw)):
            name = f"{key}_{view}"
            cut = make_cutout(keyed(region))
            cut.save(ROOT / "cutouts" / f"{name}.png")
            layout["bounding_boxes"][name] = cut.getchannel("A").getbbox()
            parts[who, view] = trim(cut)
        draw_sheet(who, [parts[who, view] for view in VIEWS])
    (ROOT / "layout.json").write_text(json.dumps(layout, indent=2) + "\n", encoding="utf-8")
    draw_edges(parts)
    draw_compare(parts)


if __name__ == "__main__":
    main()

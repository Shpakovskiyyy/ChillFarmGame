from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont


ROOT = Path(__file__).resolve().parent
SETS = ("a", "b")
VIEWS = ("front", "left", "back")
LABELS = ("FRONT", "SIDE", "BACK")
HEIGHT = 825
BASELINE = 960
PAPER = "#EEEAE0"
INK = "#3E2B1B"
QA_BG = "#202830"


def foreground(image):
    mask = Image.new("L", image.size)
    # Peach skin stays warm, while the key has strong red and blue over green.
    mask.putdata([255 if min(r, b) - g < 30 else 0 for r, g, b in image.get_flattened_data()])
    return mask


def split_views(raw):
    mask = foreground(raw).filter(ImageFilter.MinFilter(3))
    occupied = mask.getprojection()[0]
    starts = [x for x, value in enumerate(occupied) if value and (x == 0 or not occupied[x - 1])]
    ends = [x + 1 for x, value in enumerate(occupied)
            if value and (x == raw.width - 1 or not occupied[x + 1])]
    figures = [(left, right) for left, right in zip(starts, ends)
               if right - left >= raw.width // 30]
    if len(figures) != len(VIEWS):
        raise ValueError(f"Expected three separated figures, found {figures}")
    gutters = [(left[1] + right[0]) // 2 for left, right in zip(figures, figures[1:])]
    cuts = [0, *gutters, raw.width]
    return [raw.crop((left, 0, right, raw.height)) for left, right in zip(cuts, cuts[1:])]


def keyed(image):
    mask = foreground(image)
    # Extend clean skin RGB into the fringe before feathering the alpha.
    core = mask.filter(ImageFilter.MinFilter(7))
    rgb = image.copy()
    for _ in range(2):
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1)):
            shifted = ImageChops.offset(core, dx, dy)
            use = ImageChops.subtract(shifted, core)
            rgb.paste(ImageChops.offset(rgb, dx, dy), (0, 0), use)
            core = ImageChops.lighter(core, shifted)
    alpha = mask.filter(ImageFilter.MinFilter(3)).filter(ImageFilter.GaussianBlur(0.55))
    rgb.putalpha(alpha.point(lambda value: value if value >= 16 else 0))
    return rgb


def solid_bounds(image):
    box = image.getchannel("A").point(lambda value: 255 if value >= 128 else 0).getbbox()
    if box is None:
        raise ValueError("Empty silhouette")
    return box


def resize_h(image, height):
    width = max(1, round(image.width * height / image.height))
    return image.resize((width, height), Image.Resampling.LANCZOS)


def make_cutout(part):
    left, top, right, bottom = solid_bounds(part)
    # Keep a small transparent border for the antialiasing filter.
    part = part.crop((left - 3, top - 3, right + 3, bottom + 3))
    height = bottom - top
    part = resize_h(part, round(part.height * HEIGHT / height))
    # Discard faint resampling halos outside the feathered edge.
    part.putalpha(part.getchannel("A").point(lambda value: value if value >= 8 else 0))
    left, _, right, bottom = solid_bounds(part)
    x = (1024 - (right - left)) // 2 - left
    y = BASELINE - bottom
    canvas = Image.new("RGBA", (1024, 1024))
    canvas.alpha_composite(part, (x, y))
    return canvas


def draw_sheet(hand_set, parts, common_height):
    sheet = Image.new("RGB", (1792, 1024), PAPER)
    draw = ImageDraw.Draw(sheet)
    title_font = ImageFont.load_default(36)
    label_font = ImageFont.load_default(25)
    draw.text((896, 160), f"HAND {hand_set.upper()}", font=title_font, fill=INK, anchor="mt")
    for index, (label, part) in enumerate(zip(LABELS, parts)):
        part = resize_h(part, common_height)
        center = round((index + 0.5) * sheet.width / 3)
        sheet.paste(part, (center - part.width // 2, 855 - part.height), part)
        draw.text((center, 879), label, font=label_font, fill=INK, anchor="mt")
    sheet.save(ROOT / "sheets" / f"hand_{hand_set}.png")


def draw_edges(parts):
    tile_width = max(part.width for row in parts.values() for part in row) + 60
    tile_height = max(part.height for row in parts.values() for part in row) + 65
    qa = Image.new("RGB", (tile_width * len(VIEWS), tile_height * len(SETS)), QA_BG)
    draw = ImageDraw.Draw(qa)
    label_font = ImageFont.load_default(23)
    for row, hand_set in enumerate(SETS):
        for col, label in enumerate(LABELS):
            part = parts[hand_set][col]
            x = col * tile_width + tile_width // 2
            y = row * tile_height
            draw.text((x, y + 11), f"{hand_set.upper()} / {label}", fill="white",
                      font=label_font, anchor="mt")
            qa.paste(part, (x - part.width // 2, y + 45), part)
    qa.save(ROOT / "qa" / "edges.png")


def main():
    for directory in ("sheets", "qa", "cutouts/a", "cutouts/b"):
        (ROOT / directory).mkdir(parents=True, exist_ok=True)
    parts = {}
    for hand_set in SETS:
        with Image.open(ROOT / "source" / f"hand_{hand_set}_raw.png") as file:
            raw = file.convert("RGB")
        parts[hand_set] = []
        for view, region in zip(VIEWS, split_views(raw)):
            cut = make_cutout(keyed(region))
            cut.save(ROOT / "cutouts" / hand_set / f"{view}.png")
            parts[hand_set].append(cut.crop(cut.getchannel("A").getbbox()))
    max_width = max(part.width for row in parts.values() for part in row)
    sheet_height = min(HEIGHT, 540 * HEIGHT // max_width)
    for hand_set, row in parts.items():
        draw_sheet(hand_set, row, sheet_height)
    draw_edges(parts)


if __name__ == "__main__":
    main()

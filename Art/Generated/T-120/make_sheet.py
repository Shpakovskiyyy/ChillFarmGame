"""Lay out the imagegen originals for concept approval and scale comparison."""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parent
SOURCE = ROOT / "source"
CONCEPTS = ROOT / "concepts"
SHEETS = ROOT / "sheets"
CONCEPT_SIZE = (1536, 1024)
RESAMPLE = Image.Resampling.LANCZOS
INK = "#263d34"
PAPER = "#e7ece7"

# Crop rectangles enclose the visible original views with a small edge margin.
# The songbird's outspread wing and standing bird overlap in x, so its full
# original composition is placed together. The side pose has its own crop.
VIEWS = {
    "Deer": ((78, 76, 840, 912), (906, 89, 1439, 922)),
    "DeerFamily": ((61, 87, 852, 897), (959, 373, 1446, 897)),
    "Rabbit": ((56, 182, 769, 825), (994, 182, 1459, 831)),
    "Fox": ((41, 235, 879, 762), (912, 227, 1485, 772)),
    "Duck": ((62, 225, 757, 825), (804, 249, 1491, 827)),
    "Songbird": ((66, 394, 674, 839),),
    "Frog": ((59, 359, 579, 702), (639, 276, 1488, 749)),
}

LABELS = {
    "Deer": "Deer — stag",
    "DeerFamily": "Deer family — doe and fawn",
    "Rabbit": "Rabbit",
    "Fox": "Fox",
    "Duck": "Duck — drake and hen",
    "Songbird": "Songbird",
    "Frog": "Frog",
}


def font(size):
    try:
        return ImageFont.truetype("arial.ttf", size)
    except OSError:
        return ImageFont.load_default(size=size)


def raw_image(name):
    with Image.open(SOURCE / f"{name}_v2.png") as source:
        return source.convert("RGBA")


def scaled(image, ratio):
    size = tuple(max(1, round(dimension * ratio)) for dimension in image.size)
    return image.resize(size, RESAMPLE)


def place(canvas, image, position):
    canvas.paste(image, position, image.getchannel("A"))


def visible_bottom(image):
    # Ignore almost-transparent edge pixels when locating the ground contact.
    return image.getchannel("A").point(lambda value: 255 if value > 20 else 0).getbbox()[3]


def make_concepts():
    for name, rectangles in VIEWS.items():
        raw = raw_image(name)
        canvas = Image.new("RGB", CONCEPT_SIZE, "white")
        if name == "Songbird":
            pair = raw.crop((65, 153, 1511, 839))
            place(canvas, pair, ((canvas.width - pair.width) // 2,
                                 (canvas.height - pair.height) // 2))
        else:
            views = [raw.crop(rectangle) for rectangle in rectangles]
            ratio = min(1.0, 696 / max(view.width for view in views),
                        888 / max(view.height for view in views))
            views = [scaled(view, ratio) for view in views]
            baseline = (canvas.height + max(view.height for view in views)) // 2
            for index, view in enumerate(views):
                center = canvas.width * (1 + 2 * index) // 4
                lift = 48 if name == "Frog" and index == 1 else 0
                place(canvas, view, (center - view.width // 2,
                                     baseline - visible_bottom(view) - lift))
        canvas.save(CONCEPTS / f"{name}.png")


def make_overview():
    card_width, picture_height = 576, 384
    card_height = picture_height + 52
    gap = 24
    width = 4 * card_width + 5 * gap
    height = 2 * card_height + 3 * gap
    sheet = Image.new("RGB", (width, height), PAPER)
    draw = ImageDraw.Draw(sheet)
    label_font = font(26)
    for index, name in enumerate(VIEWS):
        row, column = divmod(index, 4)
        row_offset = (card_width + gap) // 2 if row == 1 else 0
        x = gap + row_offset + column * (card_width + gap)
        y = gap + row * (card_height + gap)
        draw.rectangle((x, y, x + card_width - 1, y + card_height - 1), fill="white")
        with Image.open(CONCEPTS / f"{name}.png") as concept:
            sheet.paste(concept.resize((card_width, picture_height), RESAMPLE), (x, y))
        draw.text((x + card_width // 2, y + picture_height + 20), LABELS[name],
                  font=label_font, fill=INK, anchor="mm")
    sheet.save(SHEETS / "overview.png")


def person_silhouette(height):
    """Plain standing front-view human, head top to soles exactly height."""
    figure = Image.new("RGBA", (440, 1000))
    draw = ImageDraw.Draw(figure)
    grey = "#858b89"
    draw.ellipse((157, 0, 283, 149), fill=grey)
    draw.polygon([
        (178, 126), (262, 126), (266, 166), (325, 182),
        (350, 217), (375, 357), (400, 498), (410, 535),
        (397, 557), (376, 552), (360, 515), (329, 397),
        (311, 300), (301, 466), (316, 593), (301, 786),
        (285, 958), (315, 977), (316, 999), (241, 999),
        (228, 683), (220, 638), (211, 683), (199, 999),
        (124, 999), (125, 977), (155, 958), (139, 786),
        (124, 593), (139, 466), (129, 300), (111, 397),
        (80, 515), (64, 552), (43, 557), (30, 535),
        (40, 498), (65, 357), (90, 217), (115, 182),
        (174, 166),
    ], fill=grey)
    return figure.resize((round(figure.width * height / 1000), height), RESAMPLE)


# The measurements from the brief are shoulder heights for mammals and
# bill-to-tail length for the songbird. Measure those distances in the source
# views (rather than the overall height, which includes ears and antlers).
# Doe, drake, frog lengths are assumed representative sizes where unspecified.
# The fawn and hen retain their source scale relative to the doe/drake.
SIZE_GROUPS = (
    ("Deer", (VIEWS["Deer"][0],), 1.20, 500, "1.20 m shoulder"),
    ("DeerFamily", VIEWS["DeerFamily"], 1.05, 540, "1.05 / ~0.70 m shoulder"),
    ("Rabbit", (VIEWS["Rabbit"][0],), 0.25, 339, "0.25 m shoulder"),
    ("Fox", (VIEWS["Fox"][0],), 0.40, 366, "0.40 m shoulder"),
    ("Duck", VIEWS["Duck"], 0.58, 683, "0.58 / ~0.57 m length"),
    ("Songbird", VIEWS["Songbird"], 0.15, 596, "0.15 m length"),
    ("Frog", (VIEWS["Frog"][0],), 0.10, 508, "~0.10 m sitting length"),
)


def make_sizes():
    pixels_per_meter = 420
    groups = [("Person", "1.75 m height", [person_silhouette(round(1.75 * pixels_per_meter))])]
    for name, rectangles, meters, source_pixels, size_label in SIZE_GROUPS:
        raw = raw_image(name)
        ratio = meters * pixels_per_meter / source_pixels
        animals = [scaled(raw.crop(rectangle), ratio) for rectangle in rectangles]
        groups.append((LABELS[name], size_label, animals))

    gap = 24
    group_padding = 32
    widths = [max(210, sum(animal.width for animal in animals) + gap * (len(animals) - 1))
              for _, _, animals in groups]
    width = sum(widths) + group_padding * (len(widths) + 1)
    baseline = max(animal.height for _, _, animals in groups for animal in animals) + 118
    height = baseline + 116
    sheet = Image.new("RGB", (width, height), "white")
    draw = ImageDraw.Draw(sheet)
    draw.text((group_padding, 24), "Wildlife size comparison", font=font(36), fill=INK)
    draw.text((group_padding, 71), "One shared scale • standing person 1.75 m",
              font=font(23), fill=INK)
    draw.line((group_padding, baseline, width - group_padding, baseline), fill="#aab4ae", width=2)
    x = group_padding
    for (name, measure, animals), slot_width in zip(groups, widths):
        total_width = sum(animal.width for animal in animals) + gap * (len(animals) - 1)
        animal_x = x + (slot_width - total_width) // 2
        for animal in animals:
            place(sheet, animal, (animal_x, baseline - visible_bottom(animal)))
            animal_x += animal.width + gap
        center = x + slot_width // 2
        draw.text((center, baseline + 24), name, font=font(25), fill=INK, anchor="mt")
        draw.text((center, baseline + 58), measure, font=font(20), fill=INK, anchor="mt")
        x += slot_width + group_padding
    sheet.save(SHEETS / "sizes.png")


def main():
    CONCEPTS.mkdir(exist_ok=True)
    SHEETS.mkdir(exist_ok=True)
    make_concepts()
    make_overview()
    make_sizes()


if __name__ == "__main__":
    main()

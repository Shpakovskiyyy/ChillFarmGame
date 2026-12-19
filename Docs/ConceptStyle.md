# Concept style sheet: world filling

Status: first version, 2026-11-28. Step 1 of the asset pipeline ([AssetPipeline.md](AssetPipeline.md)). Art direction D15: a simple landscape with toon-styled objects; the reference game is used for its shapes, colours and stylisation only, never its assets, setting or scenes.

## The look in one paragraph

A sunny, dry Mediterranean coast. Warm limestone and sand, terracotta paths, olive and sage greens, straw-coloured dry grass, turquoise water. Shapes are chunky and simplified, painted in a few flat tones per part with soft light from above. Nothing is saturated except small accents; greens are muted towards olive and grey.

## References

Both games are references for the **art style only, not the setting**. The world is a mix of different locations; the palette and shapes below were drawn up for the dry limestone country and apply to that location, not to every one.

- **Caravan SandWitch** (main): the shapes, the sunny warm palette and the chunky, simplified forms below.
- **Herdling** (Okomotive, added 2026-12-06; second): hand-painted, brushy surfaces and soft ragged edges on foliage, grass and fur, soft haze, and quiet wind that is part of the scene. It is related but not the same: more painterly and realistic in proportion, earthier and moodier. Borrow its brushwork and wind, not its darker, muted light; the palette and shapes stay as below.

## Palette

Pulled from the reference screenshots (sRGB). Concepts, placeholder colours and the flattened textures (`blender_prep.py prop`) use these.

| Use | Dark | Mid | Light |
|---|---|---|---|
| Pine and tree foliage | `#3C5435` | `#55613F` | `#787D5B`, sage `#82937E` |
| Bush foliage | `#36462C` | `#4C5C38` | `#6E7850` |
| Trunks and twigs | `#3E2B1B` | `#61422E` | `#74563A` |
| Limestone rock | shadow `#A4AA94` | face `#DAC29C`, side `#CABC9F` | top `#ECE1CD` |
| Dry grass and straw | `#A29761` | `#C3A677` | `#D2AF86` |
| Green grass tufts | `#787D5B` | `#938756` | `#A4AA94` |
| Paths and earth | `#94704D` | `#C37F48` | `#D9BD9C` |
| Sand | `#C09F83` | `#E7D4B6` | `#F0E8D0` |
| Water | `#75A2AE` | `#ABCFD8` | foam `#E9F6ED` |

No red or orange vegetation: grass, shrubs and leaves stay olive, sage and straw.

## Meadow valley and pine mountains

The two locations picked from the region concepts (`Art/Generated/T-037/scenes/meadow_valley.png`, `pine_mountains.png`). The shapes stay chunky and flat-toned, but the colours are fresher than the dry limestone palette above, and saturated greens are fine here. The farm, the village and their people use this palette while they sit in the meadow. First version, 2026-12-14, sampled from those two images.

| Use | Dark | Mid | Light |
|---|---|---|---|
| Meadow grass and leaf crowns | `#326938` | `#7AA426` | `#B0C83B` |
| Conifer foliage | `#1C4235` | `#3B5E46` | `#6C8C4F` |
| Trunks and timber | `#4A3424` | `#83683C` | `#B08A55` |
| Granite | `#677B84` | `#8E9088` | `#B0AD9C`, top `#D1CFB1` |
| Moss | `#506D32` | `#73943A` | `#A0C74C` |
| Paths and soil | `#625D38`, soil `#6B4428` | `#B98A55` | `#D3B38B` |
| Water | `#22749C` | `#2E8FA6` | `#5CB4BD` |
| Accents (small amounts) | roof and awning red `#A8492F` | rust cloth `#C0602C` | cream `#EFE6CF` |

- **Broadleaf trees:** a thick flared trunk with a few big limbs, the crown made of rounded leaf clumps with scalloped edges, lighter on top.
- **Conifers:** drooping tiers of pointed fronds, narrow overall, dark trunk showing at the base.
- **Granite:** angular grey blocks with broad flat faces and chamfered edges; moss or grass only on top.
- **Buildings:** warm timber and cream plaster on a low grey stone base, red-brown roofs.

## Shapes

- **Umbrella pine** (the main tree): a tall trunk, slightly crooked, bare for the lower half or more, forking into three or four branches. Each branch ends in a cluster of thick, flat-bottomed pads with spiky edges; together they form a wide, high crown with gaps of sky between clusters. Dark undersides, lighter tops. Trunk red-brown, darker on one side, a dead twig or two. 3 to 5 m.
- **Broadleaf tree** (second kind): a shorter trunk and a rounder crown of the same spiky clumps, packed tighter. Same greens, a touch lighter.
- **Dry tree**: bare, twisted branches, a few small pads or none. For the desert.
- **Scrub bush**: a low mound of overlapping spiky clumps, wider than tall, sitting flat on the ground. 0.6 to 1.2 m.
- **Limestone rock**: chunky blocks in horizontal layers, flat but uneven tops, straight cut faces with chamfered corners, a crack or chip; never round pebbles except the small white stones along paths. Light top, warm front, cooler side, sage shadow under overhangs. 0.5 to 2 m.
- **Grass tufts** (made in Blender, not generated): thin upright blades in straw colours on dry ground, sage-green and short on meadows. Reeds by water a little taller and greener.

## Finish check (every generated asset, before it's accepted)

AI slop is generator output that nobody finished. A first attempt is never accepted unchecked.

- **Hands and faces:** correct finger count, fingers separate and not copy-pasted; eyes match.
- **Merged parts:** clothes, hair, straps and tools read as separate shapes, not melted together.
- **Direction:** hair, straw, planks and foliage flow in a deliberate way.
- **Intersections:** nothing pokes through something else (a post through a bucket) or floats.
- **Alignment:** rails, planks and modular edges meet without steps or gaps, including between neighbouring tiles.
- **Text:** no generated lettering on signs, textures or UI; add text by hand or with a font.
- **Light:** no painted shadows or highlights that disagree with the toon pass.
- **Close-up:** check at the closest in-game zoom, not only from the game camera.
- **Verdict:** keep, fix (Blender script or Codex correction) or redo. Background props get the same check, only later.

## Concept images (input for Hunyuan3D)

- One front view per asset, the whole object in frame, centred, on plain white. 1024 × 1024 PNG. **No ground shadow:** Hunyuan3D turns a drawn shadow ellipse into a flat disc under the mesh (seen in the first test batch).
- Flat colours from the palette, two or three tones per part, light from above. No outlines, no painted texture noise, no cast shadows across the object.
- Slightly from above for rocks and bushes (the top shows), straight on for trees.
- `Art/Concepts/draw_concepts.py` draws the first three (`Pine_Front`, `Bush_Front`, `Rock_Front`) from code, so they can be redrawn and varied by seed. Hand-drawn or image-tool concepts follow the same rules.

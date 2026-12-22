# Asset list: filling the world

Status: proposal, 2026-12-14 (T-045, Trello https://trello.com/c/ipSxEmEy). Nothing is generated until you approve it.
Merged from three drafts: gameplay needs (Astra), location scenery (Qwen), villagers and village (Claude).

## Totals (one row is one asset family; variants make the model count higher)

| Route | P1 | P2 | P3 |
|---|---|---|---|
| Tripo | 49 | 29 | 29 |
| Blender | 35 | 11 | 2 |
| Pack | 19 | 11 | 0 |

## To decide

1. **Packs or our own.** `Pack` rows are only a file-name match in the purchased packs; scale and style are unchecked. Making them with Tripo instead gives one consistent look and uses the credits.
2. **Tripo or Hunyuan.** Proposed: Tripo for everything that may ship, because Hunyuan's licence bars use in the EU, UK and South Korea (AssetPipeline.md). Tripo's own terms for your plan are not checked yet.
3. **Animals** need new rigs (bird, small and large quadruped, fish). Proposed: one animal per rig as a trial first.
4. **Species.** Crops (corn, beans, squash, melon, carrot, potato) come from the tests; apple, hen, chub and trout are proposals.
5. **Villagers.** Every new design gets your approval at the concept stage.
6. **Meshes we already have.** Blender has made limestone rocks, stumps, fallen logs, grass, reeds, ferns, bushes and three trees. The new mossy, river and granite rocks, the log pile and the dead snag are meant as additions; strike any that the existing meshes cover well enough.

## Proposed first wave (concepts, then Tripo)

- **Trees:** oak, willow, birch, Scots pine, spruce, apple tree.
- **Rocks and landmarks:** granite boulder, pine cliff face, river boulder, mossy rock.
- **Farm:** shipping bin, seed stall, scarecrow, compost bin, beehive, farmhouse, barn, henhouse, well.
- **Villagers:** store keeper, seed seller, blacksmith.
- **Animals (rig trials):** hen, farm dog, lake trout.

## Characters (11)

| Name | Category | Location | Gameplay hook | Variants | Size m | Route | Priority |
|---|---|---|---|---|---|---|---|
| Animal keeper (lanky, rubber boots, straw in hair) | villager | farm | animal care, feed store | 1 | 1.8 | Tripo | P1 |
| Blacksmith (broad, leather apron, rolled sleeves) | villager | village | tool upgrades | 1 | 1.85 | Tripo | P1 |
| Carrier (short cape, satchel, cap) | villager | village | mailbox, delivery requests | 1 | 1.75 | Tripo | P1 |
| General store keeper (stout, apron, reading glasses) | villager | village | shop hours, shop stock, friendship | 1 | 1.7 | Tripo | P1 |
| Innkeeper / cook (round, headscarf) | villager | village | delivery requests, preserves | 1 | 1.7 | Tripo | P1 |
| Seed seller (older, wide sun hat, seed pouches) | villager | village | seed stall, gifts, birthdays | 1 | 1.65 | Tripo | P1 |
| Travelling trader (big pack, layered clothes) | villager | any | market prices, rare stock | 1 | 1.75 | Tripo | P2 |
| Herbalist (shawl, basket of plants) | villager | meadow | forage, gifts | 1 | 1.6 | Tripo | P2 |
| Ranger (long coat, walking staff) | villager | pine | friendship, requests, mushrooms | 1 | 1.8 | Tripo | P2 |
| Elder (stoop, stick, shawl) | villager | village | friendship, festivals | 2 | 1.55 | Tripo | P2 |
| Children | villager | village | dressing, birthdays; own proportions and animation | 2 | 1.2 | Tripo | P3 |

## Animals (28)

| Name | Category | Location | Gameplay hook | Variants | Size m | Route | Priority |
|---|---|---|---|---|---|---|---|
| Field bird | animal | any | WildlifeRules / Scarecrow | Finch, own rig and animations for flight, landing, peck and flee, dry days outside winter | 0.22 long | Tripo | P1 |
| Farm dog | animal | farm | dressing, companion; quadruped rig | 2 | 0.6 | Tripo | P1 |
| Laying hen | animal | farm | AnimalCare | Buff and speckled, own rig and animations for walk, peck, pet reaction, rain huddle and lay | 0.45 | Tripo | P1 |
| Butterfly | animal | meadow | WildlifeRules | Own rig and animations for flutter and perch, dry spring and summer days | 0.15 span | Blender | P1 |
| Firefly | animal | meadow | WildlifeRules | Own rig and animations for drift and wingbeat, pulsing tail on dry summer nights | 0.06 | Blender | P1 |
| Frog | animal | meadow | WildlifeRules | Green riverbank frog, own rig and animations for hop, throat pulse and swim, wet or dry evenings outside winter | 0.16 long | Tripo | P1 |
| River chub | animal | meadow | Fishing | Silver flank, own rig and animations for cruise, bite and flop, static catch pose for stock | 0.32 long | Tripo | P1 |
| Lake trout | animal | pine | Fishing | Spotted back, own rig and animations for cruise, strike and flop, static catch pose | 0.48 long | Tripo | P1 |
| Wild boar | animal | pine | dressing (own rig) | sounder, solo | 0.5–1.0 | Tripo | P2 |
| Bighorn sheep | animal | badlands | dressing (own rig) | ram, ewe | 0.6–1.2 | Tripo | P2 |
| Coyote | animal | badlands | dressing (own rig) | grey, red | 0.5–0.8 | Tripo | P2 |
| Rattle snake (coiled) | animal | badlands | dressing (own rig) | coiled, slithering | 0.3–1.0 | Tripo | P2 |
| Cow and calf | animal | farm | animal care; quadruped rig | 2 | 0.9 to 1.5 | Tripo | P2 |
| Farm cat | animal | farm | dressing; quadruped rig | 3 | 0.35 | Tripo | P2 |
| Honeybee | animal | farm | Beehive | Own rig and animations for hover, flower visit and return, hide in wet weather and winter | 0.07 | Blender | P2 |
| Sheep | animal | farm | animal care; quadruped rig | 2 | 0.9 | Tripo | P2 |
| Rabbit and squirrel | animal | meadow | dressing; small rig | 2 | 0.3 | Tripo | P2 |
| Deer | animal | pine | dressing; quadruped rig | 2 | 1.4 | Tripo | P2 |
| Heron (wading bird) | animal | wetland | dressing (own rig) | grey, juvenile | 0.6–1.0 | Tripo | P2 |
| Otter | animal | wetland | dressing (own rig) | adult, pup | 0.3–0.6 | Tripo | P2 |
| Cattle egret | animal | coast | dressing (own rig) | white, juvenile | 0.4–0.6 | Tripo | P3 |
| Goat | animal | farm, coast | animal care, dressing (own rig) | billy, nanny, kid | 0.5–0.9 | Tripo | P3 |
| Duck | animal | farm | eggs, pond life; bird rig | 2 | 0.4 | Tripo | P3 |
| Fox | animal | pine | dressing; quadruped rig | 1 | 0.5 | Tripo | P3 |
| Ibex/chamois | animal | snow | dressing (own rig) | male, female | 0.7–1.3 | Tripo | P3 |
| Snow hare | animal | snow | dressing (own rig) | white, brown | 0.3–0.4 | Tripo | P3 |
| Draught horse and cart | animal | village | traveller trade, dressing | 1 | 1.8 | Tripo | P3 |

## Trees (21)

| Name | Category | Location | Gameplay hook | Variants | Size m | Route | Priority |
|---|---|---|---|---|---|---|---|
| Apple tree | tree | farm | Perennials | Sapling, immature crown, mature bare and leafy crowns, 0–3 removable fruit clusters, autumn crop | 0.6–3.5 | Tripo | P1 |
| Birch | tree | meadow | dressing, light-coloured contrast | young, mature | 5–10 | Tripo | P1 |
| Oak | tree | meadow | dressing, shade, foraging under canopy | young, mature, ancient | 6–14 | Tripo | P1 |
| Oak regrowth parts | tree | meadow | Resources / TreeRegrowth | V OakSapling and reduced OakAdult between existing stump and grown broadleaf, green and autumn | 0.5–3 | Pack | P1 |
| Willow | tree | meadow | dressing, riverbank framing | standard, weeping, flooded base (wetland) | 5–9 | Tripo | P1 |
| Larch | tree | pine | dressing, season colour change | green, autumn gold | 6–14 | Tripo | P1 |
| Mountain pine (gnarl) | tree | pine | dressing, high-altitude feel | windswept, standard | 3–8 | Tripo | P1 |
| Pine (Scots) | tree | pine | logging, dressing, forage; needs sapling and young stages for regrowth | sapling, young, mature, dead | 4–18 | Tripo | P1 |
| Silver birch | tree | pine | logging, light contrast | young, mature | 4–10 | Tripo | P1 |
| Spruce | tree | pine | logging, dressing | young, mature, tall | 5–20 | Tripo | P1 |
| Joshua tree | tree | badlands | foraging, dressing | young, mature | 2–8 | Tripo | P2 |
| Juniper (gnarled) | tree | badlands | logging, dressing | wind-shaped, sheltered | 2–6 | Tripo | P2 |
| Bald cypress | tree | wetland | logging, dressing | young, mature, ancient (knees) | 5–25 | Tripo | P2 |
| Carob tree | tree | coast | foraging, dressing | young, mature | 4–10 | Tripo | P3 |
| Maritime pine | tree | coast | logging, wind dressing | sheltered, windswept | 4–12 | Tripo | P3 |
| Olive tree (wild) | tree | coast | foraging, dressing | young, gnarled old | 2–6 | Tripo | P3 |
| Dwarf mountain pine (krummholz) | tree | snow | dressing, wind feel | wind-bent, upright | 0.5–3.0 | Tripo | P3 |
| Mountain ash (snow-capped) | tree | snow | logging, dressing | young, mature, snow-laden | 4–12 | Tripo | P3 |
| Mountain juniper | tree | snow | foraging, dressing | low, tall | 1–5 | Tripo | P3 |
| Snow-laden spruce | tree | snow | logging, dressing | light snow, heavy snow | 6–16 | Tripo | P3 |

## Rocks and landmarks (28)

| Name | Category | Location | Gameplay hook | Variants | Size m | Route | Priority |
|---|---|---|---|---|---|---|---|
| Signpost | landmark | any | dressing | F signpost, one to three blank arrow boards with farm, village or lake pictograms | 2 | Pack | P1 |
| Cobble stone | rock | meadow | path dressing, crafting | round, flat, angular | 0.05–0.3 | Blender | P1 |
| Moss-covered rock | rock | meadow | mining, dressing | small, medium, boulder | 0.2–2.0 | Tripo | P1 |
| River boulder | rock | meadow | fishing, dressing, cover | smooth, mossy, barnacled | 0.5–1.5 | Tripo | P1 |
| Slate fragment | rock | meadow | mining, dressing | shard, chunk, slab | 0.1–0.8 | Tripo | P1 |
| Cliff face (pine) | landmark | pine | exploration, mining, verticality | low ledge, tall wall, overhang | 2–12 | Tripo | P1 |
| Granite boulder | rock | pine | mining, dressing | small, medium, large | 0.3–3.0 | Tripo | P1 |
| Honey tree hollow (bee forage point) | landmark | pine | beekeeping | small knot, large hollow trunk | 0.5–3.0 | Tripo | P1 |
| Stone shrine (waystone) | landmark | pine | dressing | standing stone, small cairn | 0.5–2.0 | Tripo | P1 |
| Talus/scree pile | rock | pine | mining, dressing | patch, large pile | 0.5–4.0 | Blender | P1 |
| Mesa/cliff stack | rock | badlands | mining, exploration | short, tall, arch | 2–20 | Tripo | P2 |
| Painted stone (striped) | rock | badlands | dressing | round, flat, tall | 0.3–1.5 | Tripo | P2 |
| Petrified wood chunk | rock | badlands | mining, dressing | small, slab, column | 0.2–2.0 | Tripo | P2 |
| Sandstone arch | landmark | badlands | exploration reward | full arch, broken arch | 3–8 | Tripo | P2 |
| Slot canyon wall | rock | badlands | mining, pathfinding | narrow, wide | 1–6 | Tripo | P2 |
| Waterfall | landmark | pine | Architecture §8 water look | S SM_SM_Waterfall and Bottom_Foam, scalable drop sheet, lip and foot ring | 1–3 wide | Pack | P2 |
| Bog iron stone | rock | wetland | mining, dressing | small, medium, iron-stained | 0.2–1.0 | Tripo | P2 |
| Sunken punt (boat wreck) | landmark | wetland | story prop, exploration | intact, collapsed, mossy | 1.5–3.0 | Tripo | P2 |
| Cave mouth (coastal) | landmark | coast | exploration, mining | dry cave, sea cave | 1–4 | Tripo | P3 |
| Karren/limestone pavement | rock | coast | walking, dressing | flat gripper pattern, tilted slab | 0.5–3.0 | Tripo | P3 |
| Old watchtower (ruin) | landmark | coast | exploration | intact, half-ruin, foundation only | 3–8 | Tripo | P3 |
| Sea cliff face | rock | coast | mining, exploration | low, tall, honeycombed | 2–15 | Tripo | P3 |
| Sea stack (isolated pillar) | landmark | coast | exploration, dressing | short, tall, arch-connected | 3–20 | Tripo | P3 |
| Avalanche debris (mixed) | rock | snow | mining, exploration | fresh, settled | 0.3–3.0 | Blender | P3 |
| Frozen cairn shrine | landmark | snow | dressing | intact, buried | 0.5–1.5 | Tripo | P3 |
| Glacial erratic (dropped boulder) | rock | snow | mining, landmark | small, large, striated | 0.5–5.0 | Tripo | P3 |
| Ice-coated rock | rock | snow | mining | small, medium, cliff | 0.3–4.0 | Tripo | P3 |
| Snow-covered boulder | rock | snow | mining, dressing | bare cap, thick cap | 0.5–2.0 | Tripo | P3 |

## Plants and crops (21)

| Name | Category | Location | Gameplay hook | Variants | Size m | Route | Priority |
|---|---|---|---|---|---|---|---|
| Beans | crop | farm | CropType / Companions / CropRotation | Bean mound → paired leaves → branching bush → hanging pods, reuse bush after picking if regrowing | 0.06–0.75 | Blender | P1 |
| Carrot | crop | farm | CropType / FarmInventory | Fine seed ridge → forked sprout → feathery fan → exposed orange shoulders | 0.04–0.42 | Blender | P1 |
| Corn | crop | farm | CropType / CropShade / Companions | Kernel mound → blade → jointed stalk → tassel and exposed ears, tall neighbour | 0.06–1.8 | Blender | P1 |
| Crop damage states | crop | farm | CropGrowthPoints / Temperature / StormDamage / PestSpread | Per silhouette, drooping leaves, frost edges, snapped stem, chewed leaves with dark clusters, dried withered remains | 0.1–1.8 | Blender | P1 |
| Cultivated berry growth parts | plant | farm | Perennials | Young cane, dormant stems and 0–3 detachable summer fruit clusters on existing bush | 0.25–0.95 | Blender | P1 |
| Field weeds | plant | farm | FarmlandRevert / HasWeeds | Sparse rosettes on neglected farmland, tangled patch on tracked dirt, clear on recovery | 0.12–0.38 | Blender | P1 |
| Late harvest states | crop | farm | CropRipeness | Per annual, sagging overripe fruit → blotchy rotten plant → flat fallen fruit and stalks. Last two yield zero produce | 0.05–1.8 | Blender | P1 |
| Melon | crop | farm | CropType / Companions | Seed hill → split cotyledons → low curling vine → striped oval fruit | 0.06–0.38 | Blender | P1 |
| Potato | crop | farm | CropType / Companions | Seed potato ridge → shoots → flowering clump → yellowing top with visible tubers | 0.06–0.55 | Blender | P1 |
| Squash | crop | farm | CropType / Companions | Seed hill → broad sprout → flowering runner → ribbed orange fruit tucked under leaves | 0.06–0.5 | Blender | P1 |
| Hedge | plant | meadow, farm | natural fence alternative, berry forage | low, tall, flowering | 0.6–1.8 | Blender | P1 |
| Bilberry bush | plant | pine | foraging | bushy, fruiting, bare | 0.3–0.7 | Tripo | P1 |
| Bluebell carpet | plant | pine | dressing, foraging | dense patch, sparse | 0.1–0.25 | Blender | P1 |
| Heather/cloudberry patch | plant | pine | foraging, dressing | low mat, mid | 0.1–0.4 | Blender | P1 |
| Tumbleweed bush | plant | badlands | dressing, movement dressing | small, medium | 0.3–0.8 | Tripo | P2 |
| Cattail cluster | plant | wetland | fishing, foraging | tall, short, dry | 0.5–2.0 | Blender | P2 |
| Spanish moss strand | plant | wetland | dressing, atmosphere | draped, hanging, ground | 0.3–3.0 | Blender | P2 |
| Water lily pad | plant | wetland | foraging, dressing | flat leaf, flowering | 0.1–0.4 | Blender | P2 |
| Aloe cluster | plant | coast | foraging, healing item | small, medium | 0.2–0.8 | Tripo | P3 |
| Cistus/garrigue scrub | plant | coast | foraging, dressing | low, mid, flowering | 0.3–1.5 | Tripo | P3 |
| Alpine herb patch | plant | snow | foraging | gentian, edelweiss, thyme | 0.05–0.3 | Blender | P3 |

## Buildings and structures (37)

| Name | Category | Location | Gameplay hook | Variants | Size m | Route | Priority |
|---|---|---|---|---|---|---|---|
| Road and path kit | structure | any | RoadWidth / PathWear / QWEN-035 | Conforming edge strips for 1-wide paths and 2–3-wide roads, bend, fork, crossing, taper, trodden and healed blends on terrain | 1 pitch, 1–3 wide | Blender | P1 |
| Barn | building | farm | animals | 1 | 3 to 6 | Tripo | P1 |
| Bed | furniture | farm | FarmStation / Sleep, DayCycleSubsystem | Blue quilt, separate pillow at head, compact station footprint | 0.9 × 0.6 × 0.33 | Tripo | P1 |
| Beehive | structure | farm | Beehive | Stacked boxes, landing board, removable comb showing empty to 10 honey, near existing flowers | 0.75 × 0.75 × 1.2 | Tripo | P1 |
| Compost bin | structure | farm | CompostBin | Slatted sides, waiting pile up to 30 scraps, separate ready hatch. Three scraps per two-night batch | 0.95 × 0.95 × 1 | Tripo | P1 |
| Farmhouse | building | farm | bed, home | 1 | 5.0 | Tripo | P1 |
| Feed store | structure | farm | FeedStore | Lidded grain hopper, low and full inserts, one ration per animal | 0.85 × 0.85 × 1.3 | Tripo | P1 |
| Henhouse | building | farm | AnimalCare | Proposed rain shelter with ramp, open nest bays and liftable roof | 3 × 2 × 2.2 | Tripo | P1 |
| Lamp post | structure | farm | LampRules | F streetlamp and lantern, separate emissive panes for dawn and dusk | 2.4 | Pack | P1 |
| Processing shelf | furniture | farm | PreserveJar | S SM_Shelf, rows of snap points for individual jars | 1.2 wide | Pack | P1 |
| Rain barrel | structure | farm | RainBarrel | Open top, spigot, movable water disk from empty to 200 units, storm and rain share the fill | 0.8 × 0.8 × 1.1 | Blender | P1 |
| Scarecrow | structure | farm | Scarecrow | Straw crossbar figure with loose sleeves, 4-tile circular protection radius | 1.8 | Tripo | P1 |
| Seed stall | structure | farm | FarmStation / Buy | Low counter, red canopy, removable trays facing the player | 1 × 0.95 × 1.25 | Tripo | P1 |
| Shipping bin | structure | farm | FarmStation / ShippingSubsystem | Sloped lid on separate hinge, empty and loaded inserts, clears overnight | 0.76 × 0.76 × 0.69 | Tripo | P1 |
| Windbreak | structure | farm | StormShelter | Tall woven screen with braced ends, centre post marks default 2-tile square radius | 1 × 0.3 × 1.8 | Blender | P1 |
| Wooden fence kit | structure | farm | FenceShape | Post, end, straight, corner, tee, cross, rotated to all 16 masks, rails meet at mid-edge | 1 pitch × 1.1 high | Blender | P1 |
| Old stone wall (crumbled) | structure | meadow | mining, dressing, boundary | knee-height, chest-height | 0.4–1.2 | Tripo | P1 |
| Wooden bridge kit | structure | meadow | Architecture §8 roads and rivers | Repeat deck, abutments, posts, rails and sloping approaches, adapt F bridge_wood profile to road widths | 1 span unit × 1–3 wide | Blender | P1 |
| Abandoned hersche/forestry shed | structure | pine | storage, dressing | intact, derelict | 2×2×2.5 | Tripo | P1 |
| General store building | building | village | shop | 1 | 5.0 | Tripo | P1 |
| Market stall | structure | village | ShopStock / MarketPrice | F market_v and market_shelf, canopy raised or packed, removable stock trays | 2 × 1 × 2.3 | Pack | P1 |
| Shop front | building | village | ShopHours / ShopStock | Counter window, folded and closed shutters, blank hanging emblem, clear approach tile | 3 × 1 × 3 | Blender | P1 |
| Smithy (forge, anvil, quench barrel) | structure | village | tool upgrades | 1 | 3.0 | Tripo | P1 |
| Village well | structure | village | dressing | 1 | 2.0 | Tripo | P1 |
| Abandoned mine entrance | structure | badlands | mining, exploration | timber-framed, collapsed | 1.5×2×2 | Tripo | P2 |
| Mailbox | structure | farm | QWEN-072 mailbox, queued | F mailbox, empty and raised flag with visible envelope | 1.25 | Pack | P2 |
| Paddock gate | structure | farm | dressing | F fence_door_gate, hinged leaf fitted between posts | 1 wide | Pack | P2 |
| Sprinkler | structure | farm | QWEN-066 sprinkler coverage, queued | Cross nozzle, ring, raised rotor for tiers 1–3 covering 4, 8, 24 neighbours, centre excluded | 0.3–0.65 | Blender | P2 |
| Storage chest | furniture | farm | StorageStacks | Proposed F treasurechest and separate top, open and shut, distinct from shipping bin | 0.9 wide | Pack | P2 |
| Bench | furniture | village | dressing | F bench, short and long | 1.6 long | Pack | P2 |
| Flower Fair arch | structure | village | QWEN-070 festivals, queued | Spring 13, curved frame with sockets for existing flowers and scripted leaf swags | 3 × 0.6 × 3 | Blender | P2 |
| Harvest Fair stand | structure | village | QWEN-070 festivals, queued | Autumn 16, F market_shelf and hay tiers, reuse crop items and crates | 2 × 1 × 1.5 | Pack | P2 |
| House kit | building | village | VillageSites / Architecture §8 building | Grid foundations, straight and corner walls, door and window bays, gables, ridge, roof ends, chimney, fit S trims | 1 bay × 3 storey height | Blender | P2 |
| Snow Feast table | furniture | village | QWEN-070 festivals, queued | Winter 25, F table, cookingpot, bowls and bread, snowy edges | 2.4 × 1 × 0.8 | Pack | P2 |
| Village houses | building | village | VillageSites / Architecture §8 NPC homes | Three F BP_BLD_house candidates, low cottage, tall gabled home, deep porch home, accessible door tile | 5 × 5 to 7 × 6 footprint | Pack | P2 |
| Dry-stone wall (coast style) | structure | coast | boundary, dressing | low, tall, ruined | 0.5–1.5 | Tripo | P3 |
| Abandoned alpine hut | structure | snow | shelter | intact, ruin, buried in snow | 2–4 | Tripo | P3 |

## Props and items (41)

| Name | Category | Location | Gameplay hook | Variants | Size m | Route | Priority |
|---|---|---|---|---|---|---|---|
| Chopping and mining upgrades | prop | any | ChopHits / ToolUpgrade | L1–3 collars and reinforced bits fitted to existing axe and pick, power 2, 3, 4 | 0.2–0.55 | Blender | P1 |
| Chopping marks | prop | any | ChopHits | Shallow notch, deep pale wedge at trunk base, remove on break | 0.18–0.45 | Blender | P1 |
| Cut wood | item | any | Resources chopping | V FirewoodLog and FirewoodPile, oak and pine end grain | 0.45–0.9 | Pack | P1 |
| Fishing float and line | prop | any | Fishing / T-013 | High contrast bobber, floating and submerged bite poses, line attaches to existing rod tip | 0.14 float | Blender | P1 |
| Apple | item | farm | Perennials / PreserveJar | F food_apple, stem socket and picked form | 0.12 | Pack | P1 |
| Bean pods | item | farm | FarmInventory / Produce | Curved green pod, three tied pods | 0.18 | Blender | P1 |
| Carrot root | item | farm | FarmInventory / Produce | F food_carrot, trimmed single and bunch | 0.25 | Pack | P1 |
| Compost | item | farm | CompostBin / SoilFertility | Dark crumbly scoop, sack insert and scattered top dressing | 0.3–0.8 | Blender | P1 |
| Corn cob | item | farm | FarmInventory / Produce | F food_corn, half husked, loose or stacked | 0.24 | Pack | P1 |
| Feeding trough | prop | farm | FeedStore / AnimalCare | F trough, empty and filled | 1.2 long | Pack | P1 |
| Grain ration | item | farm | FeedStore | Scoop of kernels, loose heap to fit trough and sacks | 0.25 | Blender | P1 |
| Hoe upgrade heads | prop | farm | ToolUpgrade / ToolArea | L1 banded, L2 broad, L3 split blade for 3 and 5 in line then 3 × 3, keep grip | 0.2–0.42 | Blender | P1 |
| Honey harvest | item | farm | Beehive | Amber comb wedge, hexagonal honey pot with wax cap | 0.18 | Tripo | P1 |
| Melon fruit | item | farm | FarmInventory / Produce | F food_watermelon, whole striped oval | 0.32 | Pack | P1 |
| Nest and eggs | item | farm | AnimalCare / GetEggs | F basket and food_egg, empty, one or two removable eggs | 0.36 nest, 0.08 egg | Pack | P1 |
| Potato tubers | item | farm | FarmInventory / Produce | F food_potato, single and soil-flecked pile | 0.14 | Pack | P1 |
| Preserve jar | item | farm | PreserveJar | Empty, filled with fruit, sealed ready after three nights, colour by fruit | 0.22 | Tripo | P1 |
| Rotten scraps | item | farm | CompostBin | Brown split roots, soft fruit, spoiled ears and pods from late harvest meshes, loose or heaped | 0.15–0.4 | Blender | P1 |
| Sacks | prop | farm | FeedStore / ShopStock | F sack, tied and open for grain insert | 0.65 | Pack | P1 |
| Seed packets | item | farm | FarmInventory / StallSeeds | Flat folded packets with cob, pod, squash, melon, carrot or tuber emblem, single and tray stack | 0.16 | Blender | P1 |
| Squash fruit | item | farm | FarmInventory / Produce | F food_pumpkin, short stem, orange and green skins | 0.35 | Pack | P1 |
| Watering can upgrades | prop | farm | ToolUpgrade / ToolArea | L1 narrow rose, L2 fan, L3 triple rose for 3, 5, 9 tiles, keep handle | 0.12–0.32 | Blender | P1 |
| Berry handful | item | meadow | Perennials / Resources picking | Blue berry clusters for cultivated and wild harvest, loose and punnet fill | 0.12 | Blender | P1 |
| Brushwood | item | meadow | Resources bush picking | W small_branch, loose twig and tied kindling from scrub | 0.35 | Pack | P1 |
| Fallen dead pine (snag) | prop | pine | wood, dressing, insect forage | short, long, skeletal | 2–8 | Tripo | P1 |
| Log pile (wild) | prop | pine | woodcutting bonus, dressing | fresh, rotting | 0.5–1.5 | Tripo | P1 |
| Picked mushroom | item | pine | Mushrooms / Resources picking | F food_mushroom, single cap and stem matched to existing clusters | 0.16 | Pack | P1 |
| Quarried stone | item | pine | Resources mining | W small_stone, angular grey fragment and stack | 0.2–0.4 | Pack | P1 |
| Noticeboard | prop | village | delivery requests | 1 | 1.8 | Tripo | P1 |
| Produce crates | prop | village | ShopStock / DeliveryRequest | F crate and box_lid, empty, filled and closed for handoff | 0.6 wide | Pack | P1 |
| Seasonal stock display | prop | village | ShopStock | Swap inserts using listed items. Spring seed packets, summer melons, autumn squash, winter preserves, year-two saplings | 0.7 × 0.45 | Blender | P1 |
| Hat set | item | any | swappable hats on every human | 10 | 0.3 | Tripo | P2 |
| Skeleton tree (bleached) | prop | badlands | dressing, story | trunk only, roots, branch-fan | 1–4 | Tripo | P2 |
| Letter | item | farm | QWEN-072 mailbox, queued | Folded envelope and opened sheet, wax seal, no writing | 0.2 | Blender | P2 |
| Flower pots | prop | village | dressing | S ClayPot round, square and hanging, reuse existing blooms | 0.25–0.6 | Pack | P2 |
| Gift parcel | item | village | Gifts / Birthdays | Plain wrap and birthday bow, handoff pivot | 0.26 | Blender | P2 |
| Lantern Night strand | prop | village | QWEN-070 festivals, queued | Summer 14, sagging cord, round and folded light shades with emissive cores | 4 long | Blender | P2 |
| Storage barrels | prop | village | dressing | F barrel, closed upright and side stack | 0.95 | Pack | P2 |
| Washing line | prop | village | dressing | F clothesline between posts or wall hooks | 3 long | Pack | P2 |
| Peat block (cut) | prop | wetland | fuel, dressing | fresh, dried, stacked | 0.2–0.5 | Blender | P2 |
| Driftwood pile | prop | coast | wood, dressing | fresh, bleached, mossy | 0.3–2.0 | Tripo | P3 |

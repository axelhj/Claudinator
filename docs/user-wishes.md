# What the user wants

The user's asks and decisions, from the reviews after stages 3, 6, 7 and 9 and the review
rounds of steps 20–36. Check new work against this before showing it.

## Look
- **No visible grids:**
  - Streets curve, branch and end in cul-de-sacs.
  - Only downtown has a grid, and an irregular one.
  - Nothing lines up with the 256 m cells.
- **Houses:**
  - Modest, varied villas, placed unevenly: 1–3 storeys, 2–3 windows across (4 is rare).
  - Nothing wide or covering much ground, and no lot-wide slabs.
  - Sheds and garages in the yards.
- **Downtown:** human scale, with high-rises of 9–22 storeys on 18–34 m plots. Either
  buildings reach the street or the ground is paved. The plaza is a park, and more parks are
  welcome.
- **Neighbourhoods:** many, with many fenced plots. Every place needs a road or a dirt road
  to it.
- **Fields:** varied fences, but none round fields. Fields have crisp borders and rows up
  close.
- **Land:** mountains are slopes, not stairs. Trees are mixed and bushes too, not only pines.
- **Roads:** kerbs and sidewalks are liked and must join up. No floating discs, and no kerb
  rings in the middle of junctions.
- **Trees:**
  - Fuller crowns.
  - Leaf cards are liked; the textured see-through shells inside them stay.
  - Opaque lumps that read as balls from below are not wanted.
  - Detail as before out to about 120–150 m.
  - Crowns never cut into buildings.

## Play (asked before stage 10)
- **Follow camera:** loose, never fixed to the player.
  - It orbits, and swings behind the direction of travel after a moment.
  - It aims a little ahead of and above the player.
  - After standing still a while it re-centres gently.
  - It never overtakes a fast car.
- **Collision:** stays simple (jumping; steep hills stop you).
- **Animation:**
  - Switches states smoothly and leaves room for combat items.
  - People walk upright with calm arms and planted feet.
- **Cars:** hit cars react physically, then carry on where they were going. Cars drive arcade
  style: grippy and fast, and they stay on four wheels.

## Decisions taken
- **Trees:** baked leaf textures instead of per-pixel patterns (step 25: "roughly double fps").
- **Clouds:** marched at half resolution with a depth-aware composite (step 29: "option one").
- **Missions:** stay planned as stage 19 (see `ROADMAP.md`).

## Working style
- Short sessions and early results, YAGNI, few bugs.
- A plan followed step by step.
- Short docs: detail invites drifting into details, and the tests guard against regressions.
- Questions as numbered plain text, not dialogs.
- Keep the CPU free: the heavy debug suite runs only at stage ends.

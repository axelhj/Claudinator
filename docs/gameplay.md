# Gameplay

What the play should feel like is in [user-wishes.md](user-wishes.md). Missions are planned
in [ROADMAP.md](ROADMAP.md).

## Controls
- **Mouse:** click to capture it, or hold the right button. Esc frees it and opens the menu.
- **Fly mode:** WASD, Q/E down/up, Shift fast, the wheel sets the speed.
- **Third person** (Tab toggles):
  - Space jump, Shift sprint, Ctrl walk.
  - F draws or holsters the gun.
  - Right click turns aiming on or off; left click fires.
  - E gets in or out of a car.
- **F5** reloads shaders and rebakes the sky, materials and impostors.

## Player and camera
- **Player:** a CharacterVirtual capsule ([physics.md](physics.md)) with the procedural
  human's animator ([people.md](people.md)): idle, walk and run blended by speed, jump, fall
  and land, plus an aim layer on the right arm.
- **Follow camera** (`follow_camera`), on springs:
  - It orbits, swings behind the direction of travel after a moment, and aims a little ahead
    of and above the player.
  - It re-centres when the player stands still.
  - The focus moves with the player before the spring, and the lead is capped at 2 m, so it
    never overtakes a fast car.
  - A sphere cast keeps it out of walls and other cars. In a car it may not look up past
    level, so it stays over the roof.
- **Tab back to play** loads the colliders where the camera is and puts the player there,
  out of any car.

## Menu and new game
- **Start screen:** a crude ImGui screen over the town. Start, or enter a seed (typed or
  random).
- **Esc menu:** resume, new game or quit. A new game rebuilds the world, the people and the
  renderer.
- **Skipping it:** `--no-menu`, shots, `--flyover` and `--frames` never show it.

## Test hooks
- `--play` and `--act aim / run / drive / watch / shoot / knock` take shots of play states.
- `--view <name>` uses the named views in `src/views.hpp`.

## History
- **11:** third person.
- **13:** animation and the item.
- **14:** driving.
- **18:** guns.
- **21:** menu.
- **24:** the cast hits cars.
- **27:** the camera lead.

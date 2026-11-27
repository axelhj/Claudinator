# People

Procedural humans, with no assets (`anim/*`, `people`). Run `--lineup` to see every variant.

## How they are made
- **Rig:** 20 bones, sized by sex, height and girth. Rest rotations are identity, so clip
  rotations are about the character's own axes.
- **Clips:**
  - Authored as key poses, with the legs solved by IK: feet planted, torso upright, arms calm.
  - Clips play in place; the controller moves the body.
  - Aiming blends the Aim clip on a right-arm mask.
- **Animator:** a locomotion state machine with crossfades and lean, an aim layer, and an
  item in the hand or at the hip.
- **Bodies:**
  - Elliptic tubes blended across the joints.
  - Painted per triangle, so clothes have crisp edges.
  - Faces with nose, ears and eyes; skin tones; hair or a hat.
- **Outfits:** tracksuits, flannel and jeans, polos, blazers, dresses.
- **Variants:** 24 per seed, with 0 the player. Each is one skinned mesh. Skin weights are
  quantised to sum to exactly 255, and the matrices carry the render offset.
- **Getting up after a ragdoll:** from the back (Death played backwards) or from the front
  (GetUpFront) ([physics.md](physics.md)).

## History
- **13:** a CC0 robot via glTF.
- **17:** procedural humans; the robot and cgltf are gone.
- **18:** ragdolls and getting up.

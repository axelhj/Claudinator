# World landscape and access
1. Measure the seed-42 landscape and identify terrain, river, forest and cloud reference views.
2. Add regional variation to inland plains, mixing broad level ground with knolls, elongated ridges and occasional peaks. Preserve coastal grades and the existing massif.
3. Refine both visible river banks in the near two cell detail rings, with continuous boundaries and the existing bed and water level.
4. Break up periodic water reflections with filtered, spatially varied ripples.
5. Keep detailed crowns longer around 50 m while preserving distant coverage and complementary transitions.
6. Stabilize cloud sampling at cloud height and check thin edges under motion.
7. Double the finest expanded map tier to 16384 pixels across with lazy generation and bounded working memory.
8. Connect underserved settlements to the road network, including shore access and water crossings appropriate to islands. Verify routes are usable.
9. Build Release, test each changed system, inspect representative views and record outstanding verification.

## Review decisions

- Use a shared river bank curve so close and coarse tiles meet at their boundaries.
- Keep the 8192-pixel metro backdrop and load visible tiles for the 16384-pixel tier on demand.
- Inspect the tree fade start under sustained load and use a horizontal flyover at cloud height.
- Verify shore access through the actual road graph. Reuse existing island bridges and harbour approaches where available.

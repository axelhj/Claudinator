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

## Verification

- Release passed all 29 CTest groups and the optional GPU compositor test. The tests cover the river bed and shoreline across a mixed-detail cell seam, shore gates, road graph connectivity, and the strait bridge on seeds 42 and 7.
- Seed 42 retained about 3 m of relief in the sampled plain near town. Inland plain samples reached about 189 m. The existing massif generator was kept separate from the plains adjustment.
- Captures covered `river-lowland`, `river-crossing`, `ridge-country`, `hillside`, and the expanded map at the metro boundary. The 16K tier loads 512-pixel tiles with filter borders over a 4096-pixel backdrop. Its cache is capped at 96 visible tiles.
- A horizontal `clouds-in` flyover at 1510 m averaged 189 FPS at native 1080p on an RTX 3050 Laptop GPU. Cloud rendering averaged 1.97 ms on that route. The captures sample one seed and flight path.
- Island access uses the existing harbour and bridge systems. The road solver tries alternate land approaches and connects isolated town components where it finds a dry route.
- Seed 42 native 1080p spawn averaged 59 FPS across 600 measured gameplay frames, with a 26.03 ms p99. Adaptive near and middle tree thresholds settled at 87 m and 510 m. The world plan took 5.03 s in this run.

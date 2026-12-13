# Landscape revision plan

These user priorities supersede previous card defaults for city scale and tree LOD. Existing uncommitted skyline work is preserved separately.

139. Building fades: keep complementary opaque pixel coverage and stable lighting. Use the finer shadow caster throughout transitions so a coarse envelope cannot darken detailed buildings midway. Check daylight/night transitions.
140. Dense grass: increase rooted coverage using overlapping cards and a denser deterministic planting grid. Preserve road, water, building and slope exclusions. Check eye-level and elevated views.
141. Tree LOD: replace middle-distance polygonal crowns with the shared baked tree atlas already used at far distance. Preserve detailed close trees, side/top views and cutout rendering. Disable tree LOD, canopy and leaf-sampling dithering; use clean cutoffs and alpha-tested texture coverage.
142. Distributed settlements and highways: replace giant continuous metro footprints with compact cities. Scatter smaller cities and Victorian/suburban/rural villages along the large mainland, joined to terrain-aware highways. Preserve water and mountain reservations. Validate determinism, dry sites, route connectivity and city size limits.
143. Precision report: document coordinate frames, float resolution at distant locations, physics/shader risks and integer limits. Do not alter coordinate or precision behavior.

Build Debug and Release, run focused suites serially, inspect silent screenshots and record blockers. One commit per completed numbered step with Codex trailer; tag only completed stages.

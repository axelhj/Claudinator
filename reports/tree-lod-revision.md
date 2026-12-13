# 144. Sparse middle-distance trees and detailed close stems

User requested a lighter tree representation within1km, smooth dithered LOD transitions, and better close stems. This supersedes step141's no-dithering choice.

The close mesh is used within roughly102m when fine cells are resident. The middle mesh retains up to48 actual textured leaf cards distributed over the detailed crown and a simple tapered trunk; it contains no polygonal bulb shell. Middle meshes remain available from coarse cells within1km. Shared baked billboards take over around1000m. Complementary pixel masks blend distance transitions over70m, and cell replacements, side/top views and the far canopy handoff also dither.

Detailed stems have20-sided curved taper across10 longitudinal segments, root flares and buttress roots. Broadleaf/oak branch rings are rounder; palms have14 stem sections with20 sides, and pines have segmented tapered stems. Mid-distance trunks remain inexpensive.

Debug and Release plant suites passed, including new checks for every tree model: middle meshes are smaller than close meshes, close bark has more than twice the middle bark geometry, middle normals are unit length, and far billboards remain12 vertices. Existing placement and clearance checks also passed. git diff --check passed.

Inspected stems-final.png and forest-final.png under .tmp/tree-revision/. Release,RTX3050 Laptop/OpenGL4.6,seed42,time60,1280x720,default features. Close view:0.75M visible triangles,2.84ms plant GPU,7.52ms final frame. Elevated forest:0.83M visible triangles,1.28ms plant GPU,7.32ms final frame. These are single-frame observations, not benchmark distributions. Static views verify appearance and shader execution; they do not prove every moving transition is artifact-free.

Prior uncommitted broad skyline files are preserved. Graphics runs used silent --shot and exited.

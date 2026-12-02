# Possible follow-up improvements

These notes sit outside the current roadmap.

- Adaptive LOD could use sustained CPU and GPU frame-time statistics to change
  how far costly detail draws. Use a rolling frame-time average and p95 to
  avoid reacting to individual stalls. Shorten high-detail ranges first, keep
  far roads and trees present, preserve silhouettes at street level, and
  recover quality slowly after sustained headroom. Compare close-to-ground
  and fast flyovers with a fixed-LOD baseline and check for visible switching.

- Compare far skyline density with the street view. Test how much additional
  low-rise coverage improves the aerial view at the current mesh budget.
- Recheck cloud filtering at flight altitude. The `megacity-wide` view still shows
  bands on some cloud faces.
- Profile initial megacity loads and rapid altitude changes separately. Keep the
  street-level and fast-flight test routes so changes can be compared.
- Check low-speed watercraft and aircraft camera motion near the edges of the
  enlarged regions. Walking and free-camera precision are covered by the new
  regression and provide a comparison for the vehicle paths.

# Vehicle and rendering follow-up

1. **Render scale and clouds.** Add a scene render-scale option with native HUD
   and menu rendering. Compare opaque and fading tree LODs against the cloud
   depth limit. Track the cloud-shadow coordinates and inputs through an
   adaptive draw-distance change from a moving street camera.
   The current cloud ray limit samples opaque depth. The tree transition
   passes carry separate depth, so check both when reproducing the overlap.
2. **Cockpits and moving geometry.** Capture the same aircraft and car cockpit
   views, then capture consecutive frames with a moving camera. Check the car
   windshield pillars, dashboard clipping, aircraft interior and red wingtip
   overlap. Compare shadow and material flicker across the same frames.
3. **Handling.** Reproduce the slide and understeer on dry asphalt around
   70 km/h. Measure steering response and tire slip with a repeatable route
   before adjusting grip, steering response or vehicle balance.
4. **Aircraft audio.** Audit the existing engine and airflow mix. Make engine
   response audible under throttle and keep the current airflow character
   below 1000 km/h. Build a stronger turbulence impression above that speed.
   Compare cockpit and exterior listening at matched gain.

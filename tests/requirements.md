# World and gameplay regression checklist

Use these prompts to review appearance, behaviour and performance in the running game.

Run `ctest --preset release-full` or `ctest --preset debug-full`. The `requirements` check verifies that each [required test](required_cases.txt) is in the full run and that every non-benchmark case is selected exactly once. Rebuild first. Run `ctest --preset release-full -R '^(requirements|urban_relief)$'` to focus on city relief and test registration.

## Visual and performance review

- [ ] Start seed 42 without a named view. Compare the city skyline, downhill sight lines, planted sidewalks and district seams. Inspect a desert or rainforest start as well. Named views use a larger survey around the same location.
- [ ] Compare `--view district-free --province -15 15` and `--view district-court` on seed 42. Check that the shopfronts and inner streets follow the corners and that aerial tree shadows stay soft.
- [ ] Check `--view megacity`, `--view district-slope`, `--view greenway-survey --province -15 15` and `--view esplanade`. Look for hovering entrances, sharp empty lawns, missing curbs and obstructed bays.
- [ ] Check the yellow witness plus, red report plus, pause totals and Help. Confirm that small gun shop markers are legible.
- [ ] Inspect irregular cloud edges, smoke, embers, ash, stumps, rubber trees and bamboo. Drive through low plants and check that they move aside.
- [ ] Time cold city and corner transfers on an idle machine. Record the full pause separately from the two-second planning target. Record street frame time and p99 with cars and pedestrians, then check streaming in a flyover.

## Stability of requirements and regressions

Many non-benchmark tests encode strict requirements and tried-and-true regression- and playtest findings. A failed test is likely to demarcate significant regressions that have been found and corrected previously. As such be very careful when finding test case failures. Report a justification before changing, reducing or removing an existing test-case. Performance regressions are similarly grave. When implementing or altering a feature, old requirements could be replaced wholesale, on the other hand, so be mindful of this when observing test failures.

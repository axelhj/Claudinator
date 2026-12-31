# World and gameplay regression checklist

Use this list when changing a generator, its defaults or its rendering. The boxes are prompts for each review. Strikethrough marks items guarded by at least one named test below the item. A passing test covers only the behaviour it exercises. Keep the visual checks below for appearance and feel.

Run `ctest --preset release-full` or `ctest --preset debug-full`. The `requirements` check verifies that each named test is in the full run and that every non-benchmark case is selected exactly once. Rebuild first. Run `ctest --preset release-full -R '^(requirements|urban_relief)$'` to focus on city relief and test registration.

## Cities and terrain

- [ ] ~~About 15% of polygonal courts use independently placed corners. Paths, entrances and corner lots use the same positions.~~

  `districts: fifteen percent of polygon courts use independent corner positions`

- [ ] ~~A plain city stays low after street and terrain generation.~~

  `continental plains: reserved city stays low through the normal detailed survey`

- [ ] ~~The actual market streets on both sides of the starter city stay accessible.~~

  `urban boulevards keep both sides of the actual streamed starter centre clear`

- [ ] ~~Each continent has at most five large plains and at most two cities on them. Flat lots and locally level stretches can occur anywhere.~~

  `continental plains: no more than five broad plains or two plain cities on any continent`

- [ ] ~~Ordinary apartment and commercial entrances have frequent planting, with room for access.~~

  `planted fronts: ordinary apartment and office approaches share the same planting density`

- [ ] ~~Shop doors and loading lanes remain clear of planting.~~

  `planted fronts: shop entrances and loading lanes remain free`

- [ ] ~~A car can climb the steep approach to a desert precinct garage.~~

  `sloped entrances: a hatchback clears the uphill desert precinct driveway from the sidewalk`

- [ ] ~~Continental surveying preserves airfields, city rings and cross-border links.~~

  `continental surveying preserves airports, town rings and road and rail seams`

- [ ] ~~The city reached by a normal launch has visible hills in developed areas, including the formerly flat seed 7 starting city.~~

  `urban relief: a formerly level city has rolling streets`

- [ ] ~~Most cities have a mix of gentle stretches, rises and dips. Check real streets generated through the same starting region selection as the game. A city can occupy a plain.~~

  `urban relief: everyday streets cross varied ground across the continents`

- [ ] ~~Adjacent surveys agree on city heights. Airport plates and province edges stay fixed.~~

  `urban relief: settlement contours keep runway plates and tile edges unchanged`

- [ ] ~~A new streamed region cannot reuse a reference or neighbouring test fixture.~~

  `urban relief: test fixtures distinguish reference worlds and streamed provinces`

- [ ] ~~The starter city leaves space for suburbs, apartments and industry alongside a smaller tower district.~~

  `districts: starter city reserves its core for towers, housing belts and working outskirts`

- [ ] ~~The mix of districts varies. Some cities omit entire district types.~~

  `districts: entire cities can specialise or omit individual business and industrial quarters`

- [ ] ~~Streets have varied block sizes, merged lots and roughly one polygonal block in five.~~

  `districts: merged lots span former streets and one in five blocks has angled sides`

- [ ] ~~Market grids keep the same proportions. About 15% of polygonal dividers have a freely placed intermediate corner, with access to the square and market hall preserved.~~

  `regional planning combines lots and gives one in five market blocks angled sides`

- [ ] ~~Open space between neighbourhoods has planted parkland and paths.~~

  `greenways: gravel paths and hardwood groves fill open Midtown seams`

- [ ] ~~Narrow gaps have paving and screened side walls, including where two cells meet.~~

  `districts: adjacent cells agree on the pavement, drains and walls of a narrow passage`

- [ ] ~~Planted avenues support angled, parallel and perpendicular parking.~~

  `esplanades: starting provinces contain walkable gardens and every orientation of parking`

- [ ] ~~Bays can run along the outside curb or the promenade.~~

  `esplanades: outside rows put trees at the sidewalk and open their bays toward traffic`

- [ ] ~~Iberian harbour walls and courtyard halls are separate features. Halls are enterable.~~

  `Iberian ports keep their courts inland with walkable arched halls`

- [ ] ~~Inland plazas can have stone halls too.~~

  `a broad inland plaza can carry a stone hall independently of a quay`

- [ ] ~~Quarries cut into terrain and retain a drivable approach.~~

  `quarry: a delivery van can drive down to the working floor and back`

- [ ] ~~The distant rainforest retains its tall canopy.~~

  `rainforest: the elevated canopy continues across distant mountain forest tiles`

## Travel and driving

- [ ] ~~General roads keep clear of runway plates, including oblique corners.~~

  `road survey excludes the whole crossing runway and short clips of a rotated airport pad`

- [ ] ~~Low plants bend aside as vehicles cross cell boundaries.~~

  `bushes: low plants share vehicle footprints, including reversing across a cell seam`

- [ ] ~~Motorcycles keep pulling through turns within their grip limit.~~

  `a superbike can use straight line power through half lock and still pull at full lock`

- [ ] ~~Military aircraft can fire at the expected intervals without using the player's infantry stock.~~

  `aircrew can fire both weapons without spending infantry ammunition`

- [ ] ~~Road edges, widening sections and elevated junctions remain closed.~~

  `road meshes: joined bends, width changes and exposed banks at elevated junctions`

- [ ] ~~High piers on mountain passes are reserved for occasional ravines.~~

  `mountain roads: alpine contours save tall piers for ravines`

- [ ] ~~Steep summer bridge approaches keep a sedan and motorcycle stable at 90 km/h.~~

  `mountain grip: steep bridge entries, decks and exits in summer at 90 km/h`

- [ ] ~~Rolling off the throttle tightens a motorcycle turn.~~

  `rolling off progressively spends the drive reserve above half lock on either surface`

- [ ] ~~Grip follows paving across plazas, sidewalks and building forecourts.~~

  `paved city ground has road grip on sidewalks, frontage and plazas but grass remains loose`

- [ ] ~~A motorcycle can be used inside an office lobby.~~

  `a bike left inside an office lobby can be mounted and dismounted with F`

- [ ] ~~Hedges yield to collisions. Multiple panels share the response.~~

  `hedges: compression springs back without multiplying forces across joins`

- [ ] ~~F2 recalls and seats the driver in the latest vehicle.~~

  `pressing F2 recalls the last vehicle and immediately seats the player at the current position`

- [ ] ~~Continental maps share road and railway connections with detailed surveys.~~

  `continental chart: keep the shared road and rail gates at each map scale`

- [ ] ~~Scenic markers lead to real mountain roads even on a different continent.~~

  `continental chart: lazy scenic markers land on the same road in a new window`

- [ ] ~~Teleport loading pauses the simulation.~~

  `map teleport: loading settles only the passenger while simulation clocks stand still`

- [ ] ~~Airfields survive unloading and returning from a distance.~~

  `aircraft stands: sparse regional arrivals keep the whole apron at distant coordinates`

- [ ] ~~Isolated old airfields have timber hangars and a usable runway.~~

  `abandoned: isolated runway with a weathered timber hangar and a clear taxi path`

- [ ] ~~The stored bomber can be boarded and drops five bombs per second.~~

  `bomber: board the stored plane and hold release for five bombs a second`

- [ ] ~~A successful bomb release is audible.~~

  `audio: bomb hatch seats then latches once and falls quiet`

## Buildings, police and replay

- [ ] ~~Seven office silhouettes have fitted ground and upper wings, matching collision and clear lifts.~~

  `tower designs: seven office silhouettes have fitted bays, working cores and matching physics`

- [ ] ~~The seven roof designs leave stair exits clear at all three distances.~~

  `tower crowns keep a stair opening, a clear exit and a distinct silhouette at each detail level`

- [ ] ~~Apartments vary between floors and have one to seven rooms.~~

  `apartment suites vary across floors from studios to seven-room plans`

- [ ] ~~Most row houses have one to three floors.~~

  `one, two and three storeys are common and taller row houses are rare`

- [ ] ~~Residents are visible through open entrances and keep their positions.~~

  `preview residents are animated and keep their positions when the door opens`

- [ ] ~~Cars can leave and return to apartment, office and police garages.~~

  `a hatchback and sedan can reach the street and return to apartment, office and police stalls`

- [ ] ~~Witnesses report after three minutes if still able.~~

  `police: witnesses report after three minutes only if still able to call`

- [ ] ~~Report value controls search radius, capped at 10,000 km.~~

  `police: seven billion saturates the perimeter at ten thousand kilometres`

- [ ] ~~A patrol needs a sighting to start chasing. Reinforcements cannot extend the same pursuit indefinitely.~~

  `police: incoming units cannot restart the pursuit timer for the same crime`

- [ ] ~~Escalation can bring in motorcycles, helicopters and SCRAM vans.~~

  `police: escalation deploys motorcycles, vans and airborne helicopters`

- [ ] ~~Investigating smoke alone does not implicate the player.~~

  `police: an unwitnessed fire calls a cruiser without blaming the player`

- [ ] ~~Replay cameras follow the player on foot and in each class of transport.~~

  `replay frames every transport mode relative to its recorded body at planetary coordinates`

## Damage and recovery

- [ ] ~~Dust and smoke rendering stays inside each volume’s projected screen bounds.~~

  `plumes: clipped screen bounds cover every visible point, even when flying through dust`

- [ ] ~~A second fire does not extend an existing wildfire's lifetime.~~

  `fire front: two wave origins merge deterministically without extending deadlines`

- [ ] ~~Startup adapts the damage budget to measured throughput.~~

  `damage budget adapts to measured object throughput`

- [ ] ~~Nearby damage remains available and distant damage reloads on return.~~

  `damage index: nearest cells survive and sleeping damage returns without loss`

- [ ] ~~Lobby windows can be shot out from indoors.~~

  `pistol shots from a remote office lobby break the aimed panes from the inside`

- [ ] ~~Direct rockets detonate parked, driven and traffic cars.~~

  `RPG: direct rockets detonate parked, driven and traffic cars at contact`

- [ ] ~~A traffic car hit by a flamethrower burns before exploding once.~~

  `plumes: a flamethrower hit on passing traffic burns before one audible blast`

- [ ] ~~Wrecks keep some body colour for at least seven minutes.~~

  `afterglow: cooling smoke ends before the body paint turns to carbon`

- [ ] ~~Only seven or more floors failing together produce a block-sized dust cloud.~~

  `a block-wide dust cloud requires at least seven floors failing in one building on one tick`

- [ ] ~~Flares can start fires except in winter or snowfall.~~

  `flare: winter, selected snow and a receding snowfall all prevent ignition`

- [ ] ~~Shrubs burn away and stay gone after reloading.~~

  `fire history: shrubs burn away in unloaded cells and stay gone after a save round trip`

- [ ] ~~A wildfire expires after five actual hours, including unloaded areas.~~

  `fire history: five hours across multiple saved stands on an unloaded continent`

- [ ] ~~Offline fire catch-up occurs once without advancing the player or day clock.~~

  `world save: offline forest damage catches up once without advancing the player or day clock`

## Visual and performance review

- [ ] Start seed 42 without a named view. Compare the city skyline, downhill sight lines, planted sidewalks and district seams. Inspect a desert or rainforest start as well. Named views use a larger survey around the same location.
- [ ] Compare `--view district-free --province -15 15` and `--view district-court` on seed 42. Check that the shopfronts and inner streets follow the corners and that aerial tree shadows stay soft.
- [ ] Check `--view megacity`, `--view district-slope`, `--view greenway-survey --province -15 15` and `--view esplanade`. Look for hovering entrances, sharp empty lawns, missing curbs and obstructed bays.
- [ ] Check the yellow witness plus, red report plus, pause totals and Help. Confirm that small gun shop markers are legible.
- [ ] Inspect irregular cloud edges, smoke, embers, ash, stumps, rubber trees and bamboo. Drive through low plants and check that they move aside.
- [ ] Time cold city and corner transfers on an idle machine. Record the full pause separately from the two-second planning target. Record street frame time and p99 with cars and pedestrians, then check streaming in a flyover.

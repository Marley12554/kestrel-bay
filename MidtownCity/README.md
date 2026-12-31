# Midtown Manhattan | Fifth Avenue

Run `git lfs pull` from the repository root to download the map before the first launch. Run **Play NYC.cmd** from the repository root to play with Unreal Engine 5.9 on Windows. **Launch.cmd** opens the project for editing. Press Play inside the editor to generate the city. The entry level is empty until play begins. The original module and project file still use the name KestrelBay.

The game starts on Fifth Avenue next to the blue sedan. Click the game window to capture the mouse.

## Xbox controller

Connect an Xbox controller in Windows and focus the game window. Press **Menu** to see the controls. The game switches prompts as you move between the controller and keyboard. Push the right stick up to look up.

| Situation | Controls |
| --- | --- |
| On foot | Left stick to walk, right stick to look, hold LB to sprint, A to jump |
| Near a vehicle or a door | Y to enter or exit a stopped car, X to enter or leave a building |
| Driving | Left stick to steer, RT to accelerate, LT to brake and then reverse, A for the handbrake |
| Driving camera | Right stick to look, release to ease back to center or click to center immediately, RB to change cameras, hold LB for slow motion |
| Freecam | B on foot to start or stop flying, left stick to move, RT to rise, LT to descend, hold LB to boost |
| D-pad | Up for headlights, down for suspension, left for time of day, right for rain |
| Map | View to open, left stick to pan, RT to zoom in, LT to zoom out, click the left stick to recenter or the right stick to see all boroughs |
| GPS | Aim the center crosshair and press A to set a waypoint, X to clear it, Y to travel, B or View to close |
| Menu | A for fullscreen, X to reset on Fifth Avenue, Y to start the circuit, B or Menu to return |
| Menu settings | D-pad left or right to adjust look speed, up for ambient occlusion, LB for camera shake, RB for planar reflections |

## Keyboard and mouse

| Control | Action |
| --- | --- |
| F11 or Alt + Enter | Toggle fullscreen |
| H | Show the cursor and controls. Click **Fullscreen** or **Exit fullscreen**. Press H or Esc to resume mouse look. |
| Mouse, WASD, Shift | Look, move, sprint |
| E, WASD, Space | Request a stop, enter or exit, drive, handbrake |
| C, J, L | Cycle cameras, change suspension height, switch headlights |
| Hold T while driving | Ease into 0.35× slow motion and release to return to normal |
| K | Toggle chase camera shake and cornering roll |
| P | Toggle the extra planar reflection pass on wet streets |
| F, Q / E | Toggle free flight, descend / ascend |
| I | Enter the Empire State lobby or Copper Kettle near the entrance, or leave |
| R, N, O | Toggle rain, time of day, ambient occlusion |
| M, H, + / - | NYC map, controls, look sensitivity |
| On the map | Wheel or +/- zoom, drag or WASD pan, Z all boroughs, X recenter |
| Left click, right click | Snap GPS to a connected street, remove waypoint |
| Enter on the map | Move the car and driver to the selected road |
| 1, 2 | Reset on Fifth Avenue or start the five-checkpoint circuit |

## Driving the fleet

Every road vehicle uses the same actor for traffic, parking and player control. Walk up to a front door and press **E** or **Y** on Xbox. Approach the bus on the curb side. A slow driver can stop for you. Stay near the door until the handoff finishes. To leave, stop somewhere with room beside a door and press the same button. Vehicles you have driven remain parked with their damage during this session.

| While driving | Keyboard | Xbox |
| --- | --- | --- |
| Cycle chase, distance and cockpit cameras | C | RB |
| Horn | Hold V | Hold left stick click |
| High beams | B | Tap X |
| Left or right indicator | Z or X | Hold X and tap D-pad left or right |
| Hazards | G | B |
| Automatic wipers | F | X + A |
| Hood or rear access, when stopped | U or Y | Hold X and tap D-pad up or down |
| Doors, when stopped | Backslash | X + B |
| Emergency lights on service vehicles | Tab | X + RB |

Each vehicle has an editable child of `BP_MidtownVehicle` under `Content/Vehicles`. The C++ controller drives the same Chaos rigid body through a handoff, with custom wheel contacts for the driver and ground-constrained motion for other traffic. This keeps collision damage and vehicle settings attached to the car.

## Lighting, water and driving

Use **N** to change time of day. Look south along Fifth Avenue in daylight to see shafts of sunlight between the buildings. **R** alternates between rainy and dry pavement. Drive through a puddle and look at the reflections near the tires. The chase camera eases into turns, checks for obstructions, pulls back with speed and widens its field of view under acceleration. Hold **T** for a smooth speed ramp. It slows the entire simulation, including the circuit timer.

This Windows build targets DirectX 12 and Shader Model 6. Supported GPUs use hardware ray tracing for Lumen lighting and reflections. The fallback uses screen-space lighting and reflections. A 576 × 324 mirrored camera adds off-screen reflections to wet streets. It switches off indoors, in aerial map view and on dry streets. Puddle depth and roughness control where these reflections appear, and the moving surface distorts them. If you need a lighter graphics setting, press **P**. **H** shows the current settings.

A 192 by 192 shallow-water grid follows the player or sedan. Rain and tires disturb the surface. The simulation updates height and velocity at 90 Hz, and the pavement material uses the resulting slopes to bend reflections. This is a local ripple simulation for puddles. It does not simulate flooding, runoff or water entering buildings.

The scene uses two HDR environment maps, ray-marched volumetric clouds, four cascaded sun shadow maps, contact shadows and separate night and daylight grades. Shaded windows also reflect the daytime panorama. Metallic paint has a clear coat and fine flakes. Streetlights, headlamps and taillights feed into the bloom effect. A seeded generator builds detailed hydrants, bollards and water tanks. It samples the surveyed roof heights before placing tanks.

## Scope

This project uses the original Midtown survey, including the stepped crowns, the Fifth Avenue set, both furnished rooms, signals, taxi route, pedestrians and sedan. The highest-detail facade trim is baked around Fifth Avenue. The outlying Kestrel Bay map is still available in the original game. The weather, lighting, pedestrian movement and car handling have been rebuilt in Unreal. Original custom effects and audio are not reproduced one for one. The sedan uses a Chaos chassis with four suspension traces and speed-sensitive steering. Building footprints have solid vehicle barriers with continuous collision detection and a swept box check. The two walk-in entrances stay open to visitors. The taxi and traffic cars use movable Chaos bodies. The sidewalk posts, hydrants and bollards stay fixed. Pedestrians use jointed animation, including a fall and recovery on contact.

The expanded street scene has 108 walkers, 96 street lamps and 21 signalled intersections on Fifth, Sixth and Madison Avenues from 32nd to 38th Street. Signal timing, signs, pedestrian routes and lighting are artistic approximations. The pedestrians use the same head scan with different clothes and accessories. The architectural scans supply surface detail on the original survey geometry.

## Driving and collisions

The driving camera returns to the car's heading over 0.45 seconds when you release the right stick. Mouse look, walking, and freecam keep the direction you choose.

Traffic and the taxi can slide and spin on the flat street network. Their collision boxes clear the pavement and curbs. The player's car keeps its independent suspension.

The player, taxi and traffic now transfer momentum on impact. A collision releases the traffic controller while the car slides. Hard impacts can disable a car until the traffic pool recycles it. Mesh dents follow contact position and impulse. They change the appearance of the panels while the collision box stays stable. Press **1** to reset and repair the Tesla. The wheels are a modeled interpretation of the 18-inch [Photon covers](https://shop.tesla.com/product/model-3-18_-photon-wheel-cover). The game adds overlapping road support at tile boundaries and an extra collision surface below surveyed land.

The pedestrian rig includes shaped jackets, trousers, shoes, buttons, hats and cuffs. Injured walkers move with a limp and hold an arm close after getting up. The temporary lens effect clears faster with speed. Pools use the same planar capture as the wet road and expire after 28 seconds. Press **P** to disable the planar pass.

## Vehicle detail

The Model 3 uses its curved roof panel, windshield, rear window and side glass with a separate tinted, translucent material. The material picks up reflections and changes with the viewing angle and time of day. The sheet metal keeps the original clear coat.

The roadster uses the [Artec car scan](https://www.artec3d.com/3d-models/car), and the Tesla keeps the Model 3 mesh. The other twelve designs use models by [vinish.dev](https://vinish.dev/free-3d-models/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The [source manifest](Tools/fleet_sources.json) lists each title, credit, source URL and original SHA-256. Adaptations include axle and body sizing, revised normals, texture atlases, driving controls, light circuits, working panels, mirror mounts and lower-detail meshes. The van has cargo shelving and the bus uses a new livery. Bus stops use [MTA Current Bus Stops](https://data.ny.gov/Transportation/MTA-Current-Bus-Stops/ai5j-txmn), matched to the street graph. Routes, schedules and driver behavior are approximations.

The game includes the converted meshes, textures, Blueprints and traffic data. To rebake, put the GLBs under the manifest filenames in `MergeTools` beside `MidtownCity`. Run `Tools/fleet_mesh.py` with NumPy and Pillow. Build KestrelBayEditor, then run `Tools/fleet_assets.py` through Unreal's PythonScript commandlet with `-AllowCommandletRendering`. Regeneration rewrites Blueprint defaults. For the traffic data, run `Tools/traffic_rules.py` with the same roads2.csv used by nyc.py and the MTA export named transit-base.csv. The optional `-FleetCheck` development flag runs the vehicle checks, saves views under Saved and exits.

After preparing the base scan, run node MidtownCity/Tools/coupe_uv.js and run Tools/coupe_detail.py with the same Python setup. Tools/vehicle_maps.py reads the original car_pbr.zip in MergeTools. Tools/vehicles.py builds M_ScanCoupe and M_PanoramaGlass with the Unreal PythonScript commandlet and -AllowCommandletRendering. The game loads the finished assets directly.

## Five-borough expansion

The city map and GPS use NYC Open Data [street centerlines](https://data.cityofnewyork.us/d/inkn-q76z), [building footprints](https://data.cityofnewyork.us/d/5zhs-2jue) and [borough boundaries](https://data.cityofnewyork.us/d/gthc-hcne). These are game adaptations. The original detailed Midtown scene stays intact. The other districts use simplified building exteriors, flat roads and bridge decks at street level. The simulation is local. Moving cars, crowds and illuminated displays populate nearby streets. Distant new building tiles are destroyed behind the camera and reconstructed from the survey on return. The original Midtown meshes are hidden at distance. GPS uses shortest street distance, follows recorded travel directions and snaps to reachable road nodes. The map is aligned with the Manhattan grid.

[Car](https://www.artec3d.com/3d-models/car) by [Artec Group Inc.](https://www.artec3d.com/), under [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) per the source archive. Reduced mesh, baked vertex colours, adjusted scale, orientation, paint and lights. Used for traffic and original 3D billboard displays. The pedestrian rig uses rigid joint segments for the head, shoulders, elbows, hips and knees.

The game reads prebuilt Network.bin, Blocks.bin and Coupe.bin in Content/Bay. Tools/nyc.py streets and Tools/nyc.py blocks rebuild the map from the downloaded CSVs in MergeTools using numpy, pyproj, shapely, Pillow and mapbox-earcut. Extract the OBJ and base colour from the licensed archive under MergeTools/car, run node MidtownCity/Tools/obj_faces.js, then Tools/traffic_scan.py read with Python. Add -MidtownTest -CityCheck for a brief city playtest.

## Rebuilding

The project includes its baked map and materials. To refresh the map from the Godot preview project, run Godot 4.7.1 with --path pointing at preview and --script pointing at MidtownCity/Tools/export_midtown.gd. Use Forward+ with graphics enabled for MultiMesh transforms. Tools/footprints.gd exports the ground-level building outlines from meshes/footprints.res to Content/Bay/Footprints.bin. Run it with the same project path whenever the survey changes. The Unreal -MidtownTest flag runs a temporary drive and impact check and saves screenshots to Saved. Tools/materials.py regenerates the facade and sedan material via Unreal's PythonScript commandlet with -AllowCommandletRendering. To regenerate just the wet road graph, use Tools/road.py with the same commandlet and forward slashes in the script path. To refresh the HDR environments, run Tools/hdri.gd with the original Godot project and then Tools/import_lighting.py with Unreal's PythonScript commandlet. These steps use the sibling MergeTools directory for format conversion. The game itself uses prebuilt cubemaps and textures. The -MidtownTest run also saves daylight, sky, speed ramp, high-speed chase and reflection comparison frames.

## Credits

[Asphalt 02](https://polyhaven.com/a/asphalt_02), [Qwantani Night Pure Sky](https://polyhaven.com/a/qwantani_night_puresky) and [Urban Street 04](https://polyhaven.com/a/urban_street_04) come from the original game’s Poly Haven CC0 assets.

The city survey comes from the [Technical University of Munich and NYC Open Data](https://www.asg.ed.tum.de/gis/projekte/new-york-city-3d/). Building additions and interiors are artistic interpretations.

[2024 Tesla Model 3](https://sketchfab.com/3d-models/2024-tesla-model-3-fd22be415215453693d67e33aa7812d0) by [RBLXSupercars](https://sketchfab.com/RBLXSupercars), additional upload credited to brandonleong28, from erictfree/Carbon-Footprint-AI-Visualizer. [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Rescaled, reoriented, separated into chassis and wheels, and adapted with new paint and lights.

[Brick Wall 005](https://polyhaven.com/a/brick_wall_005) and [Large Sandstone Blocks](https://polyhaven.com/a/large_sandstone_blocks) are from Poly Haven under CC0. Additional surfaces include [Red Brick 03](https://polyhaven.com/a/red_brick_03), [Concrete Pavement 02](https://polyhaven.com/a/concrete_pavement_02) and [Marble Tiles](https://polyhaven.com/a/marble_tiles), also from Poly Haven under CC0.

Infinite, 3D Head Scan by Lee Perry-Smith, based on a work at [Triplegangers](https://www.triplegangers.com/), is licensed under [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). The mesh and color map were sourced from the [three.js LeePerrySmith sample](https://github.com/mrdoob/three.js/tree/dev/examples/models/gltf/LeePerrySmith). Changes include cropping to the head, resizing for the animated bodies, sampling color onto vertices, varying tones and adding hats. See [scan credits](https://sketchfab.com/3d-models/head-lee-perry-smith-4d07eb2030db4406bc7eee971d1d3a97).

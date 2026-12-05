# Meshy models: status and drop-in specification

## Status
The Meshy account (100 credits) signed in through the CLI. Every text-to-3D request came back with:

> 402 `plan_upgrade_required`: "Task creation on the free plan is no longer supported."

No credits were spent. The raw responses are in `meshy_work/`. The game ships with **procedural models built in code**, so it runs fine without any of these:
- Camera: `camcorder.cpp` → `BuildCamera`
- Mechanic and guard: `npc.cpp` → `BuildCharacter`
- Robot, weapons and range props: `sandbox.cpp`, `items.cpp`
- Shop: `world.cpp`

**Honest limitation:** the engine has no GLB/glTF importer yet. To use Meshy output you also need to:
- add a loader (for example the single-header `cgltf`)
- turn the meshes into `MeshBuilder` vertices
- map bones onto the existing rigs: 15 bones for the NPCs, 9 for the robot

The specification below is what to generate so the models fit the existing gameplay without retuning grips, colliders or animation.

## Conventions for every asset
- Units are **metres**, real-world scale. **+Y up.** The front of the object faces **−Z** (OpenXR/glTF forward).
  The origin is where stated for each asset.
- Format: **GLB**, PBR metal/rough. Keep to one 1024² texture set per prop, or 2048² per character.
- Triangle budget (Quest 3 at 72 Hz): props ≤ 3k, camera ≤ 6k, characters ≤ 12k, robot ≤ 15k.
- Put files in `app/src/main/assets/models/` with the file names below. Each one replaces the procedural model with the same role.

| File | What it replaces | Size (W × H × D) | Origin | Prompt (Meshy text-to-3D, art style "realistic") | Material notes |
|---|---|---|---|---|---|
| `camera.glb` | Handheld camera | 0.07 × 0.085 × 0.17 m body, lens sticking out 0.045 m at −Z | Centre of the body | "1990s handheld consumer camcorder, faded cherry-red painted plastic shell with worn edges, black rubber belly grip, short zoom lens with knurled ring, flip-out-free rear LCD, red record button on top, small red tally light at front, fabric wrist strap on both sides, game prop" | Red painted plastic (rough 0.45), rubber (0.9), lens glass very dark and glossy. Keep the rear screen as a separate flat material named `screen`; the live viewfinder is drawn there. |
| `mechanic.glb` | Mags, the mechanic | 1.68 m tall, A-pose | Between the feet | "middle-aged woman mechanic, dry observant expression, olive work overalls with tool pouches on the belt, rolled sleeves, hair tied back in a bun, stitched name patch on the chest, worn boots, game-ready character, A-pose" | Fabric (0.9), skin (0.6). Rig with 15 bones: pelvis, spine, head, jaw, 3 per arm (upper arm, forearm, hand), right index finger, 2 per leg (thigh, shin). |
| `guard.glb` | Dale, the guard | 1.78 m tall, A-pose | Between the feet | "friendly heavy-set night security guard, navy uniform shirt with breast pocket and gold badge, black trousers, short hair and moustache, rain-darkened shoulders, game-ready character, A-pose" | Same rig as the mechanic. |
| `robot.glb` | Maintenance robot | 0.6 × 1.75 × 0.4 m | Between the feet | "decommissioned industrial maintenance robot, chunky torso with three removable bolted shell panels (chest, left, right), visible pulsing pump in the chest cavity, two accordion rubber bellows on the back, exposed cables and coolant hoses, single-lens head with status lights, worn green-grey paint" | Make the shell panels **separate meshes** named `panel_chest`, `panel_left`, `panel_right`; they detach in-game. The pump and bellows are separate meshes so they can animate. |
| `sidearm.glb` | Pulse sidearm | 0.035 × 0.13 × 0.2 m | The grip, where the palm sits | "compact sci-fi pulse pistol, angular slab sides, copper rail on top, chunky trigger guard, matte black polymer with brass accents" | The muzzle points −Z. |
| `launcher.glb` | Rivet launcher | 0.08 × 0.18 × 0.7 m | The rear grip | "two-handed industrial rivet launcher, rear pistol grip and vertical fore grip, drum magazine, yellow-and-black hazard paint, scuffed steel" | Fore grip centre at (0, −0.1, −0.17) from the origin. |
| `flashlight.glb` | Flashlight | Ø0.045 × 0.24 m | The middle of the barrel | "heavy aluminium torch flashlight, knurled barrel, rubber tail cap, wide reflector head" | The beam points −Z. |
| `baton.glb` | Weighted baton | Ø0.035 × 0.55 m | The grip | "weighted rubber-coated maintenance baton with textured handle and wrist loop" | |
| `mug.glb` | Mug | Ø0.085 × 0.1 m, handle on +X | The base centre | "chipped white enamel coffee mug with dark rim and large handle" | Ceramic. |
| `radio.glb` | The broken radio on the counter | 0.32 × 0.18 × 0.12 m | The base centre | "1970s portable transistor radio with wood side panels, silver speaker grille, dial window, back cover off showing circuit board" | |
| `booth.glb` | Security booth (optional) | 3 × 2.6 × 3 m | The floor corner at (6.5, 0, −9) | "small security guard booth with glass walls on two sides, metal roof, desk with CCTV monitor" | Glass must stay a separate transparent material. |

## Grip locations the game already expects
- **Camera:**
  - Main hand on the side (strap side), index on the top record button, thumb by the rear buttons.
  - Support hand from underneath, about 0.07 m below the centre.
- **Mug:** handle on +X at mid-height. A second grip wraps around the body.
- **Launcher:** rear grip at the origin, fore grip as given above.

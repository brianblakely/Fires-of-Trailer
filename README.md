# Ashfall · Fires of Trailer

A single-player Unreal Engine 5.9 prototype for x86_64 Linux. Pilot Kestrel 07 through a 5 × 5 km industrial basin. Its 9.15 m frame once hauled steel for the high lines. Now the same machine pays for its own repairs.

## Play

For the packaged Linux build, keep the whole `Saved/Releases/Linux/` folder together and launch from the repository root.

```sh
./nix-develop -c ./Saved/Releases/Linux/FiresOfTrailer.sh
```

To run the source build with Unreal Engine installed, use

```sh
./nix-develop -c bash scripts/play.sh
```

The script builds the C++ module and starts the game through the editor executable. For the already-built project, use `./nix-develop -c unreal-editor -game`. The editor map holds lighting, atmosphere and player start. Play creates the districts, rigs and combat effects at runtime.

Press **F** to explore, **Enter** to deploy on a contract or **Space** for the 40-second prologue. Enter skips it. On the first contract, follow the gold diamond along the railway. Look for a striped case on the right, near the first lamp. Move close and press **E** to stock up on repair parts.

| Action | Keyboard and mouse | Controller (Xbox layout) |
| --- | --- | --- |
| Deploy, skip or redeploy | Enter | A |
| Watch the prologue | Space on title | Y on title |
| Move and aim | WASD and mouse | Left and right sticks |
| Track a visible target | T | Right stick click |
| Boost, climb | Hold Shift, hold Space | LB, A |
| Dodge in movement direction or backstep | Ctrl or left Alt | B |
| Fire, hold shield | Left and right mouse buttons | RT, LT |
| Fire a homing volley | Q | RB |
| Launch knee, EMP punch | X or middle mouse, then F | Y, then X |
| Salvage, patch armor | E, R | D-pad right, down |
| Start in Free Roam from the title | F | X |
| Open dispatch | Tab | Menu |
| Basin map | M in the field or dispatch | Left stick click in dispatch |
| Pick and track a map contact | Up / Down, Enter | D-pad up / down, A |
| Clear waypoint in map | Backspace | B |
| Contact a local pilot or trader within 28 m | I | D-pad right |
| Browse offers and confirm | Up / Down, Enter | D-pad up / down, A |
| Open questions from trade, replay the last exchange in conversation | V | Right stick click |
| Return to trade or leave a conversation | Backspace | B |
| Close contact or map | Tab | Menu |
| Change chapter, change page | Left / Right, Z | D-pad left / right, LB |
| Select a job in the chapter | Up / Down and Enter, or 1–9 and 0 directly | D-pad up / down, A |
| Listen to the highlighted briefing | V in dispatch | Right stick click in dispatch |
| Drop active contract | Backspace in dispatch | B in dispatch |
| Switch equipment while stationary | B in dispatch | Y in dispatch |
| Refit | G | D-pad up, or X in dispatch |
| Cockpit camera, toggle visor | C, H | Left stick click, pause menu |
| Call Last Lift after jobs 1–5 | V | D-pad left |
| New tour after jobs 1–5 while free roaming | N | RB in dispatch |
| Pause, change aim, dialogue volume or subtitles, quit | P or Esc | View |

**To fight up close**, track a hostile, dodge across its firing line and press X as you close the distance. Press F as the knee connects. A successful follow-up hits harder. Time the start of your shield to an incoming knee to stagger the attacker. You can change equipment in dispatch once stationary on the ground.

| Kit | Specialty |
| --- | --- |
| Kestrel | General use, four missiles and a visible salvage rack that grows with your inventory. |
| Shrike | Wing jets, 17% faster travel and a 0.63-second dodge cooldown. |
| Siege | Twin heavy cannons, six missiles and 22% damage reduction. Travel is 13% slower. |
| Bastion | Four articulated legs and a charged ion lance. Hold fire for 0.87 s to discharge. While airborne, release lift and hold boost to maintain altitude. |

The recorder must come home to the depot. Hold the sluice for 25 seconds in range. Hunt the red command rig at drydock, then recover all three blue cases near the relay. Jobs can be taken in any order. Switching drops the current delivery or hold progress. Paid jobs, recovered cases, parts, credits and refits persist in the local save slot `Ashfall_Kestrel_01`. The packaged and editor builds use their own save directories. Each deployment rebuilds the pilot at base and repopulates unpaid districts.

In the Furnace, enter along the middle of the melt hall. When the feed ruptures, explosions travel down both sides of the gallery. The centre lane is safe from the pressure wave. Use the shield against the patrol. The pile driver breaks a guard on contact and stuns its target for just over two seconds.

Once jobs 1–5 are paid, land within 33 m of the depot and press **V** to start Last Lift. The depot restores armor and energy. Fight off two waves for 850 credits and the convoy departure sequence. You can keep exploring afterward or press **N** to carry refits and supplies into a harder tour.

## Between contracts

Press **F** at the title to start facing Rivet Yard. Follow the cyan marker and press **I** within 28 m of Beck. You can also drop a job in dispatch with **Backspace**. The **M** map tracks people, rescue calls, battles and hunters. A cyan waypoint can coexist with a gold contract objective. Time stops while you browse.

| Workshop | Pilot | Permanent modification |
| --- | --- | --- |
| Rivet Yard | Frank Beck | Salvage winch adds one part per case or wreck. |
| Frostgate | Arthur Finch | Frost coil increases cooling by 30%. |
| Pump Nine | Walter Pike | Patch press restores 55 armor per part instead of 35. |
| Slag Bend | Jack Ward | Flux return raises idle energy recovery from 24 to 32 per second. |

Smelt three parts into one alloy at a workshop. Each installation costs two alloy and 150 credits. The fittings work across all four kits. Jack Mercer travels the east road and Tom Hale drives the outer bypass. Approach within 25 m to stop a merchant. Both sell parts and alloy, buy salvage, service rigs and scrub transponders. Supply shipments arrive every 150 seconds of field time.

**Front lines.** Union and Directorate crews fight over the four territories. Teal workshop lights mean Union control and lower prices. Red means Directorate control and a surcharge. At an uncontested workshop, supply four parts to move it one step toward the Union. During a battle, inflict 40 damage on Directorate attackers or shield within 55 m of the front for eight seconds. An assisted Union victory pays 360 credits. Nearby pilots fight in real time. Distant fronts resolve using force strength and supply from neighboring workshops.

**Maydays.** Track a call, clear any ambush and hold your shield within 23 m of the stranded rig for three uninterrupted seconds. You have 150 seconds. A rescue earns 240 credits and an alloy, and supports the local Union effort. The Directorate can seize a neutral district if its call expires.

**Bounties.** Jobs, donations, rescues and Union victories build heat. At 60 heat, a hunter can intercept you while you are between contracts. At 80 he brings a wingman. Before contact, a road merchant can remove 45 heat for 280 credits. Destroy the hunting party for 500 credits and two alloy, or keep 450 m away from the nearest hunter for three seconds to escape.

Territory, damaged battle groups, merchant routes and stock, rescue clocks, heat and installed upgrades persist in your pilot log. Starting a new contract tour keeps the basin state. The world advances during play, with no offline simulation.

## People of the basin

Open **M**, track **11 · Roll Call** and approach the board of brass tags just west of the depot. Within 28 m, press **I** to talk. Use the arrows and **Enter** to ask a question. Reed speaks the question and the other pilot answers. The game remembers a reply once you hear it through. **V** replays the exchange. At workshops and road merchants, **V** opens the conversation from trade and **Backspace** returns to the shop.

Cal Rusk keeps the register of missing workers. Ask about the tags, then about Reed's father. What you learn can open questions at **13 · Shift Clock** with Orrin Vale and **12 · Wire Walk** with Ned Bell. Look for **NEW** on the map after visiting other pilots, finishing contracts, helping a settlement or getting into trouble. The story can be followed between jobs without accepting a contract. You can revisit heard questions across tours.

**10 · Poser** patrols a 160 m stretch of the south ring road west of the Kiln Delta junction. Land at the east end and walk west along the painted line. He allows four metres of drift either side. You can stop and look around. If he sees you stray, boost, take flight or double back, he'll open fire. Solid freight stacks break his sight line. Walk the full stretch to get his permission to step off and talk to him. His unshielded rig takes three direct hits from the starting autocannon. If destroyed, he stays down until a new tour.

## Four chapters and 40 contracts

Press **Tab** for dispatch. Each chapter has two pages of five contracts. The numeric shortcuts apply to the chapter you are viewing, with **0** taking its tenth job. In each new chapter, completing the first nine in any order unlocks the finale.

| Chapter | What you do | Finale |
| --- | --- | --- |
| Ashfall | Run the original depot jobs and take independent work in the outer districts. | Last Lift is a separate event after the first five depot contracts. |
| Lifeline | Restore electricity, move medicine and rescue stranded pilots. | Cold iron sends you after the siege chief on the White Reach grid. |
| Counterstrike | Tap listening posts, bait gunners into mines and break the arms network. | Black flag pits you against the privateer captain and his repair escorts. |
| Inheritance | Follow the buried data line, rescue a witness and broadcast evidence of the fire. | Daybreak takes you into the marshal’s bunker. |

To try **Dead circuit**, open dispatch, move right once to Lifeline, press **V** for Beck’s briefing and **Enter** to take the job. Charge the two substations with your shield, clear the attackers and hold the bypass. A charged beam marks incoming artillery. Dodge or raise the shield before it lands.

For other operations, park by stopping on the ground within 18 m of a marker. Aerial links require a climb of 27 m. Face a lock within 19 m and use the EMP punch. If a delivery takes 40 armor damage, return to the previous pickup. Missing a timed gate also rolls back one stage. Abandoning a job or losing the rig resets that operation. Paid contracts persist. Starting a new tour resets **all four chapters**, including their finales.

## Outer districts

The five outer contracts are optional. They are available from the first deployment. Keep all five inner jobs paid to call the evacuation flight. Starting another tour resets unfinished outer jobs as well.

| Key | Area | Objective |
| --- | --- | --- |
| 6 | White Reach | Hold at the three signal towers for two seconds each. |
| 7 | Quarry | Hunt the two raiders and retrieve both flight cores from their wrecks. |
| 8 | Kiln Delta | Shoot the three fuel tanks from outside their 41 m blast radius. |
| 9 | Crownfall | Destroy both escorts to drop the siege commander's shield. |
| 0 | North road | Meet three lifters and protect them from two ambushes on the way to White Reach. |

For **The long haul**, close to within 46 m to start the column. Stay within 120 m of the lead lifter. The bars under the objective show each machine’s armor. Clear the interception patrols to get the column moving again. Delivery pays 1,700 credits and two parts per surviving lifter. If the convoy is lost, accept the job again to assemble a new one.

## Build checks and footage

The [Free Roam preview](assets/video/Ashfall-Free-Roam.mp4) visits Rivet Yard and a merchant caravan before a mayday, a Union battle and a bounty interception. The 70-second [capture script](Source/FiresOfTrailer/BasinRun.cpp) stages the pilot's starting supplies, travel cuts, heat and encounter times. It uses the live trading, movement, combat and rescue systems. Run `./nix-develop -c bash scripts/basin.sh` to rebuild it.

The [Roll Call and the Painted Road preview](assets/video/Ashfall-Pilots.mp4) shows a conversation with Rusk and both approaches to Poser. It uses scripted controls and travel cuts, resets the checkpoint between approaches and postpones other encounters. Run `./nix-develop -c bash scripts/basin.sh --pilots` to rebuild it.

The [Lifeline preview](assets/video/Ashfall-Lifeline.mp4) follows Dead circuit from the clean menu briefing through the pilot's radio response to the payout. This continuous 1080p30 run uses scripted controls and a fresh log with Railhead cleared and one purchased refit. To exercise it without rendering, run `./nix-develop -c unreal-editor -game -AshLifeline -nullrhi -nosound -unattended -usefixedtimestep -fps=30 -stdout` and look for `Lifeline PASS`.

The [two-minute gameplay reel](assets/video/Ashfall-Field-Run.mp4) uses the player camera, targeting controls, cockpit and dispatch board. Run `./nix-develop -c bash scripts/gameplay.sh` to capture it at 1080p30 and make both MP4s in `Saved/`. Allow 31 GB for temporary files. The recorder uses the same temporary files as the cinematic reel, so run the captures separately.

[FieldRun.cpp](Source/FiresOfTrailer/FieldRun.cpp) scripts the controls and resets the pilot between encounters. The final duel stages the Drydock commander in the Furnace. The capture uses a fresh in-memory log and leaves the player save untouched.

The [Cinderfall reel](assets/video/Ashfall-Cinderfall.mp4) runs for 107 seconds. It opens with the 40-second cataclysm, then cuts from White Reach to the furnace, the carrier flight and the lifter column. The HUD appears during part of the Bastion fight. The last shot follows the optics on Kestrel’s head.

The [White Reach reel](assets/video/Ashfall-White-Reach.mp4) shows the new terrain, salvage pack, dodges, knee and punch combination, and the three equipment sets. The [60-second Furnace reel](assets/video/Ashfall-Furnace.mp4) follows the cataclysm, scrap recovery, lifter convoy, melt hall and Railhead fights. The [earlier gameplay reel](assets/video/Ashfall-Gameplay.mp4) also shows dispatch and the cockpit.

```sh
./nix-develop -c bash scripts/build.sh
./nix-develop -c bash scripts/package.sh
./nix-develop -c unreal-editor -game -AshVerify -nullrhi -nosound -unattended -usefixedtimestep -fps=30 -stdout
./nix-develop -c bash scripts/reel.sh
```

Look for `FLIGHT TEST PASS` in the log. The test injects input, jumps between objectives, and directly applies some damage and timer changes. A separate traversal check moves the lifters along the entire route, clearing the ambushes automatically. The last steps also cover hover, pause, sensitivity, inverted aim and resume. The reel uses scripted driving, weapons, encounter staging and camera cuts. It records 6,420 full-HD frames at 60 fps with the stereo game mix, including the score. Both modes ignore the player save. The 720p30 MP4 is written to `Saved/Ashfall-Cinderfall.mp4`. Rendering needs roughly 54 GB of scratch space. To also encode the 1080p60 local master, run `./nix-develop -c env MASTER=1 bash scripts/reel.sh --encode-only` before discarding the temporary `Saved/Reel.bgra` and `Saved/Reel.pcm`.

### 4K and visual review

The 4K pass records 3,210 native 3840 × 2160 frames at 30 fps from the packaged game. Allow 108 GB of scratch space. Use the first command on a system with NVIDIA HEVC encoding. Omit `env NVENC=1` to use software encoding. The result is `Saved/Ashfall-Cinderfall-4K.mp4`. Once verified, the temporary `Reel.bgra` and `Reel.pcm` in `Saved/Releases/Linux/FiresOfTrailer/Saved/` can be discarded.

```sh
./nix-develop -c env NVENC=1 bash scripts/uhd.sh
./nix-develop -c bash scripts/compare.sh
```

The comparison script reads `~/Videos/trailer.mp4` and the 1080p60 master by default. It places nine pairs of frames at matching timestamps in `Saved/Cinderfall-Review.jpg`. You can pass the reference path, capture path and output image path as arguments. The review sheet stays outside the game package.

## Source and art

- [Reference study](DESIGN.md) connects trailer moments with the mechanics, timing and art direction.
- [Tetrapod.cpp](Source/FiresOfTrailer/Tetrapod.cpp) defines the Bastion hull, legs and ground contacts. [RangeOptics.cpp](Source/FiresOfTrailer/RangeOptics.cpp) builds Kestrel’s lens assemblies. [Crossing.cpp](Source/FiresOfTrailer/Crossing.cpp) coordinates the lifters and ambushes.
- [Kestrel 07](assets/blender/Kestrel07.blend) is the editable mech. Rebuild the OBJ intermediates with `./nix-develop -c blender -b --factory-startup -P assets/blender/build_kestrel.py`, then import with `./nix-develop -c unreal-editor -run=KestrelImport -unattended -nullrhi -nosound`. This regeneration replaces the authored outputs. The OBJ files are ignored. The imported static meshes are in `Content/Kestrel`.
- [Foundry materials](scripts/materials.py) can be regenerated in Unreal's Python editor. [Ruins.cpp](Source/FiresOfTrailer/Ruins.cpp) builds the industrial sites and traversal geometry. [Convoy.cpp](Source/FiresOfTrailer/Convoy.cpp) animates the five lifters.
- [Barrage.cpp](Source/FiresOfTrailer/Barrage.cpp) handles combat effects and stereo playback. [Rigging.cpp](Source/FiresOfTrailer/Rigging.cpp) builds equipment. [BasinTerrain.cpp](Source/FiresOfTrailer/BasinTerrain.cpp) builds the outer roads and glacial slopes.

## Audio

[All audio must come from ElevenLabs MCP](AGENTS.md#audio-policy). The [manifest](assets/audio/ElevenLabs/manifest.json) records each source, cast assignment and generation ID. The bank includes 206 voice lines. Contact menus, dispatch previews and story narration use clean recordings. Field transmissions use 114 radio edits, with receiver clicks cut from the shrapnel master. Accepting a previewed briefing cues Reed’s acknowledgement. A direct acceptance plays the briefing over comms. Pause to adjust dialogue volume or subtitles independently of the visor. Previously exported reels retain their original soundtrack.

```sh
./nix-develop -c python scripts/audio.py
./nix-develop -c python scripts/audio.py --check
```

The first command rebuilds the PCM files locally. The second checks the manifest and compares all bank files with the decoded recordings and their processing recipes. Neither requests new generations. Building, packaging and reel capture run the check automatically.

[The Nix flake](flake.nix) pins the asset tools and provides the Unreal installer and launcher. The editors use the host graphics driver.

## Start the editors

```sh
./nix-develop -c unreal-editor
./nix-develop -c blender
```

Run each command in its own terminal. For an interactive shell, run `./nix-develop` and use `unreal-editor` and `blender` directly. The Unreal project opens `/Game/Ashfall`. Save new levels under `Content/`.

### First install on another machine

Install Nix and sign in to [Epic's Linux downloads](https://www.unrealengine.com/en-US/linux) for the Unreal Engine 5.9.0 Linux ZIP. Pass the downloaded file to the installer.

```sh
./nix-develop -c unreal-editor --install ~/Downloads/Linux_Unreal_Engine_5.9.0.zip
```

The installer checks the engine version and refuses to overwrite an existing install. The licensed editor stays in the ignored `.unreal/UE_5.9/` directory, outside the Nix store. To reuse an existing 5.9 install, set `UE_ROOT` to the directory containing `Engine/` before launching.

## Connect Codex

Open a fresh Codex session from the trusted repository root after the editors start. Check `/mcp` for the five [project servers](.codex/config.toml). Use `codex mcp list` to inspect registration from a terminal.

| Server | Connection and use |
| --- | --- |
| `unreal` | Epic's [Unreal MCP](https://dev.epicgames.com/documentation/unreal-engine/unreal-mcp-in-unreal-editor) and All Toolsets run in the editor at `http://127.0.0.1:8000/mcp`. Check the project name before modifying a scene. |
| `blender` | The launcher enables the matching MCP for Blender add-on on `127.0.0.1:9877`. The Nix server runs in safe mode. Save editable scenes in `assets/blender/`. |
| `materialcraft` | Author material graphs and export materials or baked maps. |
| `texturecraft` | Paint meshes, bake textures and export maps. |
| `elevenlabs` | Use the hosted creative server for audio. Sign in with `codex mcp login elevenlabs` if needed. Generation can spend credits. Save masters in `assets/audio/`. |

Unreal 5.9 exposes four discovery and execution tools by default. Start with `list_toolsets` to find editor operations. Keep the unauthenticated editor listeners on loopback.

Both ArtCraft servers start headlessly through Nix. Their read and write roots are `assets/artcraft/`. Import finished assets into Unreal through the editor.

If Unreal is missing from `/mcp`, check that this project owns port 8000 and that **Auto Start Server** is enabled in **Editor Preferences → Model Context Protocol**. Run `ModelContextProtocol.StartServer 8000` in the Unreal console if needed, then reconnect Codex.

Run `nix --extra-experimental-features 'nix-command flakes' flake check` to check the asset CLIs and Blender add-on without opening the desktop editors.

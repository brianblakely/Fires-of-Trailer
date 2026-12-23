# Ashfall | Field notes

The reference is the local 107-second trailer. The cuts establish capabilities and silhouettes. They cannot tell us the machines' exact acceleration, ammunition, damage or endurance. Those values are tuning choices for this prototype.

| Reference | Reading | Playable interpretation |
| --- | --- | --- |
| 0:10–0:40 | A fire front crosses an industrial horizon, then engulfs a planetary silhouette. | A skippable 40-second memory cuts from the yards to a procedural orbital view. A survivor describes inheriting a construction rig. |
| 0:41–0:55 | A machine sifts snow-covered wreckage. Its loaded pack and the structures looming over it suggest the cost of hauling parts home. | Salvage freight and disabled machines. Spend parts on a field repair or keep them for a permanent refit. |
| 0:55–0:58 | A rig rises above an explosion and another skims almost horizontally, with bright exhaust and ground sparks. | Jump jets accelerate vertically. Directional boost works in the air and on the ground. The torso stays on aim while the legs lean and strafe. |
| 0:58–1:04 | A wide, four-legged firing stance, an incoming missile and a blue interception field appear in rapid succession. | Bastion braces on four independent feet, lifts into a hover, and charges a lance. Shielding cancels charge. |
| 1:04–1:12 | A heavy rig thrusts through dust, then a close mechanical engagement produces an electrical discharge. | A close-range left-arm strike stuns and damages nearby rigs. The trailer leaves the exact weapon and its effect ambiguous. |
| 1:20–1:30 | Multiple machines travel together and red optics stand out against backlighting. | Five heavy lifters carry rigs over the basin. The lead rig swings under the airframe as its rotors bank. The convoy returns for the depot evacuation. |

## Driving and combat

The rig stands about 9.15 m. A full ground stride reaches 17 m/s and a sustained boost reaches 42 m/s. A jet climb tops out at 23 m/s. The generator holds 100 units and recovers 24 per second at rest or while walking. Boost costs 11 per second, lift costs 21 and the shield costs 18 plus impact drain. Exhausting the reserve briefly disables those systems. Use the terrain while power returns.

The autocannon builds heat. A jam clears below 18 percent heat. Red arcs show a target in the assisted aim cone. Cover still blocks rounds. A missile volley recharges in five seconds. The EMP strike uses 20 energy and recharges in three seconds. The arm winds back, jets drive the shoulder forward and the punch lands at 225 ms. A hit breaks guard, does 98 damage and stuns for 2.15 seconds. The simulation slows briefly on contact. Firing the cannon requires lowering the shield.

A dodge plants the lead foot, drives sideways at up to 62 m/s and braces on the opposite leg. The shoulder and pelvis counterrotate as momentum shifts. A knee leaves the floor and contacts at 290 ms for 54 damage. The 1.38-second follow-up window raises the punch from 98 to 159 damage before armor. Input buffering accepts the punch 280 ms early. A shield raised within 190 ms of an incoming knee counters it. The counter window takes 1.2 seconds to rearm.

The outer ring extends the area to nearly 25 km². Four radial roads meet a rectangular bypass. Three equipment sets share a common biped. The fourth, Bastion, uses four articulated legs. Boosting after liftoff arrests vertical motion. The lance charges in 0.87 seconds for 173 base damage and 53 heat, with 1.06 seconds of recovery. A hostile lance gives 1.72 seconds of warning. The muzzle sweep stops on cover. The light raiders use close charges and countersteps. The siege commander stays shielded while either escort lives.

## North road

Three allied salvage rigs use the same hull movement as the pilot. The leading survivor sets the pace. They stop when the pilot falls behind or when intercepted at 70 m and 328 m. The escort mission ends after 493 m if at least one machine survives. Enemy gunners prefer the cargo column until the pilot draws their fire. The lifters can shoot back. Changing contracts removes both the caravan and its attackers.

The first tower link in White Reach drops a transfer gantry. The bridge is separate from the north road, so the route remains open after the collapse.

## Furnace and Last Lift

The enclosed melt hall has a clear central corridor. Enter the live portion and a one-second warning precedes the feed rupture. Twenty-two explosions travel down alternating sides of the room. Each can hit a rig within 17.6 m for 26 armor. Enemies and the pilot both take damage. The permanent fireboxes and short-lived wreck fires use separate fuel timers.

Last Lift becomes available at the depot after the five contracts. Two pairs descend over the railway, with a command rig in the second pair. Surviving both waves releases the transport convoy and pays 850 credits once per tour. A failed defence can be retried. The five contracts stay paid.

## Contract arcs and cast

The four dispatch tabs cover 40 contracts in the same industrial basin. The [operation tables](Source/FiresOfTrailer/Operations.cpp) add 164 stages to the ten original jobs. Lifeline reconnects the settlements. Counterstrike follows the men who profit from keeping them isolated. Inheritance traces an attack order from the impact craters to the marshal’s bunker. Each chapter has an independent payment record. Taking a finale requires nine payments from that chapter.

All characters are white men. The cast is heard through the machines they pilot and the recordings they leave behind. Reed’s father built the high lines, and Reed now pilots his recovered construction rig.

| Character | Role and performance | ElevenLabs voice |
| --- | --- | --- |
| Tom Reed | Kestrel 07. Understates the loss of his father. Speaks directly to him after the last fight. | Chris |
| Walter Pike | Rail dispatcher. An old hand who counts the men he gets home. | Bill |
| Frank Beck | Maintenance chief. Jokes about the machinery until he hears his brother’s voice on the furnace recorder. | Roger |
| Jack Ward | Field commander. Gives short orders and knows some of the raiders by name. | Adam |
| Arthur Finch | Signal engineer. Starts out following a voice in the snow and ends up broadcasting the evidence. | George |
| Marshal Knox | The man who ordered the attack. Speaks softly even under fire. | Callum |
| Jack Mercer | Brass Jack hauls salvage on the east road and knows how to get a name off the wanted list. | Charlie |
| Tom Hale | Long Tom drives the outer bypass. A quiet dealer who prefers the company of another set of headlights. | Eric |
| Miles | A stranded pilot trying to keep his cockpit pressurized long enough for help to arrive. | Will |
| Holt | A bounty hunter who recognizes the machine before he sees its pilot. | Harry |
| Cal Rusk | The registry clerk hangs brass tags facing inward so the wind can't sand away the names. He knows when Reed's father clocked out. | Brian |
| Ned Bell | A young lineman on the last working phone circuit. Jokes at his own expense until someone asks to hear the fault reel. | Liam |
| Orrin Vale | The timekeeper who held the last shift open for six minutes. He keeps moving the pay envelopes from one drawer to another. | Silas |
| Poser | A self-appointed road patrolman. His rules sound absurd until he tells you what used to be under that stretch of road. | Daniel |

The voice bank includes 40 briefings, 40 resolutions, ten first-person narration cues, twelve field and equipment responses, sixteen contact greetings and tips, 22 basin radio calls and 33 voiced questions with 33 replies. The [manifest](assets/audio/ElevenLabs/manifest.json) retains performance directions and the voice ID for each line. Dialogue.tsv strips those directions for subtitles.

[Conversations](Source/FiresOfTrailer/Conversations.cpp) use persistent topic names. A reply can open a question with someone else, even across a save and reload. The missing six minutes link Rusk's register, Vale's clock and Bell's fault reel. The player can piece together what happened at the chute without getting a definitive answer about Reed's father. The other pilots have their own concerns. Ask Beck about his brother after recovering the recorder, or ask Jack how a bounty hunter identifies a rig when you have a warrant.

## Life in the basin

The four workshops divide the basin into territories by distance to each yard. Their allegiance affects both local prices and armor supplied to neighboring garrisons. The pilot can fight alongside the Union, supply its workshops or stay out of the conflict. The Directorate posts warrants for pilots who interfere. Each new tour resets the job board but leaves the crews, supply routes, heat and workshop fittings in place.

[Skirmish.cpp](Source/FiresOfTrailer/Skirmish.cpp) keeps four hull readings for the active battle. At 550 m, the two squads deploy in the world. Beyond 680 m, the same hulls trade damage on the campaign clock. That separation prevents repeated spawning around a single boundary. Battle windows last up to two minutes with 75 seconds to regroup.

[WorldLife.cpp](Source/FiresOfTrailer/WorldLife.cpp) schedules distress calls separately from dispatch. A disabled worker can need a jump, be under attack or have a second ambusher waiting. A successful rescue brings the Union closer to controlling the workshop. If the sector is already contested, the rescue counts as support on that front. Warrant patrols deploy between jobs. The pilot can fight, escape or pay a dealer before contact.

[Waystations.cpp](Source/FiresOfTrailer/Waystations.cpp) builds the yards, service rigs and merchant sleds. Both traders follow the roads on independent clocks. The local offer list in [Market.cpp](Source/FiresOfTrailer/Market.cpp) is also the source of transaction costs and inventory checks.

Dispatch and narration keep the full voice range. The field chain uses a 330 Hz high-pass filter, a presence boost at 1.85 kHz, compression, saturation, two receiver low-pass filters and short keying sounds from the shrapnel recording. The mixer makes room for speech by lowering music, engines and weapons together. The same PCM and mix path feed live play and capture.

## Capture and sound

The Cinderfall reel captures all 107 seconds in-engine. It follows the complete prologue with a gantry collapse, cargo run, firefight, carrier flight, escort and a duel. The White Reach reel opens on the outer snowfield. The earlier Furnace reel condenses the prologue to seven seconds. It cuts between staged encounters using the normal combat simulation. The command rig is moved from Drydock to the Furnace for the close duel. Separate shots reset the pilot's position, equipment, parts and health. The two waves at the end of a playable tour are outside this edit.

All new audio must originate from the ElevenLabs MCP. Alongside the cast it supplied ten effects and two instrumental pieces. The 47-second prelude crossfades into the minute-long combat score. The mixer pans world-space emitters, varies playback speed, attenuates old blast tails and ducks the music during impacts. The offline recorder writes the same mix at 24 kHz. The MP4 contains a 48 kHz stereo AAC encode. In regular play a later contract can restart the score after it ends.

## Scope

Ashfall is a single-player vertical slice. The industrial basin is generated from a fixed layout with batched structures, ramps, debris and collision. The biped and tetrapod are playable. The transport aircraft fly a preset route. There is no streaming campaign, custom pilot character, walking outside the rig or authored dialogue performance. Hostiles use line of sight, strafing and jet jumps. Complex industrial geometry can still trap a patrol or put a girder between the camera and the rig. The cockpit uses a drawn instrument surround. The game renders the prologue and the reel from project assets. The source trailer is used for visual comparison only.

# Gameplay

This page describes the game's systems as they are implemented in `Source/MarsSurvival/`. Numbers are default tuning values and may change.

## Start of a mission

1. **Splash:** PARADOX logo, then the PARADOX PRODUCTION TEAM poster.
2. **Main menu:** a view through the MTV Odysseus viewport onto a procedural Mars globe. Options are BEGIN NEW MISSION, CONTINUE, SETTINGS & CONTROLS, and QUIT TO DESKTOP (which asks for confirmation).
3. **Archival briefing.** Skip it with the `-NoBriefing` flag.
4. You start **suited in SEC-01 Airlock** and watch the supply shuttle leave through the viewport.

## Suit training (Chapter I, step 1)

| # | Card | Tasks |
|---|---|---|
| 1 | Pressure & Suit | Walk through the inner hatch into the ring · stow the MCP suit at the EVA Prep rack |
| 2 | Radiation | Hold the Geiger dosimeter (4) |
| 3 | Med-Bay | Scan yourself on the scanner bed · print methylene blue at the bioprinter (hold E) · inject it from the med-kit (hold H) |
| 4 | Cold Seals | Torque a bulkhead flange (3, hold LMB) · patch a hull puncture if you find one (2) |

## Story

`UMarsNarrativeDirector` runs 81 objectives across 12 Sols in four acts. Every Sol ends with a sleep step, and the bunk refuses you until the day's work is done (unless fatigue is above 90 %). The rest terminal skips at most four hours at a time, with a 90 s cooldown.

**Act I: Isolation (Sol 1–3)**
- Sol 1: suit training, supply lockers, RTG check, Comm-Relay diagnostic, free time until 18:00 (exercise rig, hydroponics, rec console, mail), sleep.
- Sol 2: body scan, board the RV-1 rover (this unlocks EVA), drive through calibration gates CAL-1 and CAL-2, deploy seismic sensors at SEIS-A and SEIS-B (hold R), dock at the vehicle bay, sleep.
- Sol 3: download the overnight seismic data, SEIS-C, the crashed relay satellite R-3 at Beacon ALPHA, its black box, Ops Officer Hale's audio log, dock, sleep.

**Act II: Contamination (Sol 4–7)**
- Sol 4: scan, potassium iodide, CO2 scrubbing, drill an ice core at ICE-1, lift it out of the rover's rear cargo hatch, seal it into a containment crate at the packaging unit (SEC-01), carry the crate to the Xeno Lab analyzer, sleep.
- Sol 5: an order from "Earth Command" to stay inside, which A.R.I.A. says is forged, the Med-Bay medical database, drive to the BETA drill rig through a dust squall, its storage rack, drill a deep core, the BETA audio log, lift the core out of the cargo hatch and crate it, sleep.
- Sol 6: carry the deep-core crate to the Xeno Lab for the assay (this characterises the agent and yields a culture vial), mix and print the anti-parasitic serum at the bioprinter (the synthesis task; uses the vial), inject it, find where the forged order came from on the Observation Deck scanner (HORIZON page), drive west to the KESTREL, pull its cipher core from the transmitter bay, get out through the maintenance trunk, dock, then motion on CAM-06: check the Xenolab yourself (a forced encounter), sleep.
- Sol 7: O2 refill, the abandoned ARES-III outpost, its stores and Commander Vasquez's audio log, the deep crater (1–1.6 km out), drill it, Dr. Osei's audio log, dock, sleep.

**Act III: Collapse (Sol 8–11)**
- Sol 8: solar storm. Raise the EM shield, shelter in the Med-Bay, seal the hull breach the storm left, scan, inject methylene blue, sleep.
- Sol 9: the CCTV bank, walk the ring to junction J-2 (a forced encounter), start decrypting the Directorate traffic from R-3's black box, then the **RTG choice** at the grid terminal: UPLINK (decrypt tonight, heaters and scrubbers slow down) or LIFE SUPPORT (decryption takes longer), sleep.
- Sol 10: read the decrypted file, salvage the crashed LANDER for transceiver parts, drive south to the MERIDIAN for the waveguide and cryo-pump the lander couldn't give you, get out through the coolant trunk, take the salvage out of the cargo hatch, eat or drink, sleep.
- Sol 11: install the quantum transistors (Storage cargo rack A, the R-3 black box, the BETA core storage), rewire the transceiver (the wiring task), sleep. The creature always comes on this night.

**Act IV: Climax (Sol 12)**
- Align the dish (hold E to 100 %) and transmit to Earth. This ends the campaign in **victory**.

**Free roam.** On the victory screen, CONTINUE - FREE ROAM drops you back into the station. A.R.I.A. rotates standing orders every 10 minutes, and storms, drill sites and the creature stay active.

Narrative escalation raises symptom intensity, encounter pressure and storm frequency as the acts progress. Recovered logs can be reread from the pause menu.

## Body: `UPlayerBiometricsComponent`

Tracked values: cumulative radiation dose and current dose rate, inspired CO2, methaemoglobin (MetHb) %, perchlorate body burden, functional O2 saturation, extremophile bio-load, hydration, nutrition, stamina, panic and hallucination intensity.

- **Radiation** builds faster on EVA and much faster during dust storms and solar particle events. Radiation hazard zones on the surface add extra dose. Light flashes (Cherenkov-style phosphenes) become more frequent as the dose rate rises.
- **Perchlorate** from regolith dust turns haemoglobin into MetHb, and the kidneys slowly clear it. Methylene blue speeds up MetHb reduction for a limited time.
- **Functional O2 saturation** falls with low cabin pressure and with high MetHb.
- **Hypercapnia**: symptoms appear above about 5,000 ppm CO2 and become severe from 40,000 ppm.

### Disease stages

| Stage | Trigger (any of) | Countermeasure |
|---|---|---|
| 1 Prodromal | MetHb 3–10 % · rad 50–150 mSv · bio-load 0.15 | KI pills + O2 |
| 2 Acute MetHb / hypercapnia | MetHb 10–25 % · rad 150–400 · bio-load 0.40 | Methylene blue, CO2 scrubbing |
| 3 Neuro-toxic encephalopathy | MetHb 25–45 % · rad 400–750 · bio-load 0.70 | Neuro-Antitoxin + Amifostine (via xeno-analyzer assay of a bio-agent culture) |
| 4 Systemic collapse | MetHb > 45 % · rad > 750 · bio-load > 0.85 | Emergency stabilisation: hold E on the scanner bed. A lethal countdown runs |

**Lethal conditions:** MetHb ≥ 70 %, SaO2 ≤ 50 %, CO2 ≥ 70,000 ppm, dose ≥ 1,000 mSv, or ambient pressure ≤ 6.3 kPa (Armstrong limit).

## Hallucinations

Radiation, acute dose rate, hypoxia, hypercapnia and panic combine into a single hallucination intensity value. This drives:

- **Post-process:** UV warp, chromatic aberration, tunnel vision, grey-out, flashes.
- **Phantoms:** at low intensity, ambiguous sounds (hull knocking, footsteps, peripheral movement). At high intensity, shadow figures, whispers and radio voices.
- **Real structural groans** when seals contract in the cold, so sound alone can't tell you what is real.

### The creature (`UHallucinationDirectorComponent`, `AHallucinationPhantom`)

Encounter pressure is the larger of your **neglect** (untreated symptoms, plus the hours since your last medication once you are symptomatic) and 70 % of the act's escalation. Above 0.3 it is guaranteed to come, with a cooldown that shrinks from 150 s to 40 s as the pressure rises:

- **In a module:** it crawls out of a ceiling vent and drops to the floor, or it stalks you. A stalker only moves when you look away, and lunges when it gets within about 2.6 m.
- **On foot outside:** a stalker behind you.
- **In the rover:** a figure standing in the road that vanishes as you close in.
- **CCTV:** it appears on camera feeds that A.R.I.A. reports as empty.

A strike is "phantom damage": a heart-rate spike, tunnel vision, a stamina collapse and real health loss, scaled by neglect.

**Ballistic awakening:** shooting it makes it convulse, shriek and collapse into ash and static. The bullet does not stop: indoors it passes through furniture and fittings until it reaches the pressure hull and leaves an `AMarsHullBreach`. A breach whistles, flashes red and bleeds pressure until you seal it with the weld gun (2).

## Habitat: `AMarsBaseModule`

Each module simulates the following:

| System | Behaviour |
|---|---|
| Thermal | Thermostat heater against conductive loss. Nights fall to about −80 °C, occasionally −100 °C |
| Seals | Below their critical temperature, seals lose integrity and leak. Seal heaters reduce this |
| Pressure | Air escapes through punctures, breaches and seals. Life support repressurises the module. Martian ambient pressure is 0.6 kPa |
| Hull | Every bullet adds a hole. Below 35 % integrity the module **breaches catastrophically** |
| CO2 | Occupants add CO2 and the scrubber removes it. An emergency LiOH purge is available |

**Repairs:** patch punctures (sealant gun), weld the hull, service or re-torque seals (torque wrench).

**Power routing terminal:** cycles the RTG grid between BALANCED, LIFE SUPPORT, MED-BAY SYNTH, BIO-DOME HEATERS and UPLINK. Sectors without priority lose lighting. Holding E raises the EM storm shield (you patch its coil harness by hand: the wiring task) or drops it again.

## Stations

| Station | Purpose |
|---|---|
| Airlock panel | Cycle the airlock (requires the suit) |
| Suit rack | Put on or stow the MCP suit |
| O2 refill | Refill O2 |
| Dust scrubber | Decontaminate regolith dust |
| CO2 scrubber | Emergency LiOH purge (hold E) |
| Module status panel | Module readouts. Toggles seal heaters, amine scrubbers and the grow-light breaker |
| Water dispenser / food locker | Hydration and nutrition |
| Chlorella harvester | Harvest Chlorella biomass for food |
| Packaging unit (SEC-01) | Hold E with a raw core in your arms: the press seals it into a labelled containment crate |
| Xeno-analyzer / microscope / containment box | Bio-agent culture work and assay. The analyzer only takes crated samples, which you unpack in its glovebox (the unpacking task) |
| Diagnostic scanner bed | Biometric check-up (the scanner task, then the full diagnostic); emergency stabilisation (hold E). In stage 4 the diagnostic shows at once |
| Bioprinter | Synthesise medication and sealant cartridges from feedstock. Every medicine is mixed by hand first (the synthesis task); sealant just prints. The recycler reclaims one feedstock unit every 6 game hours (up to 10) |
| RTG core / power routing | Electrical grid |
| Comm-Relay terminal | Diagnostics, transistors, transceiver repair (the wiring task), transmission |
| Dish alignment terminal | Calibrate the orbital dish (hold E) |
| Storage lockers | Story supplies and data logs |
| Bunk / rest terminal | Sleep once the day's work is done, or wait up to four hours |
| CCTV bank | Six live feeds on the wall. Press E for the fullscreen security monitor (see below) |
| Exercise rig / hydroponics / rec console | Sol routine: the running and watering tasks, stress relief, food, the REGOLITH RUN arcade game and mail from Earth |
| Mission Log terminal | Manual save |

### Hands-on tasks (`UMarsMinigameWidget`)

Some jobs open a short task screen instead of a hold-E bar. ESC abandons a task; nothing is consumed until it succeeds.

| Task | Where | How |
|---|---|---|
| Watering | Hydroponics rack (you pick up the watering can) | Aim the can over four flower pots with the mouse or A/D, hold SPACE or the mouse button to tilt it. The flow gauge shows a trickle, a steady stream or a gush: a steady stream waters best, a gush washes the soil out. Bring every pot into the green moisture band and keep it there; overwatering floods a pot. R refills the can at the tap |
| Running | Exercise rig | Stride on the beat (A and D, alternating) and set the belt speed with W/S. Your heart rate follows the effort: conditioning builds fastest in the cardio zone (130–160 bpm). Above 172 you redline and burn stamina; run out and the belt slows |
| Synthesis | Bioprinter, for every medicine | Three steps: dose three reagents to the recipe ratio (hold 1/2/3 or the valves; an overdose flushes that column), then seal with SPACE; balance the reactor's temperature (A/D heater) and pressure (W/S vent) in the green while exotherms kick it around; then press SPACE as the sweep crosses the green arc, three cycles |
| Unpacking | Xenolab analyzer, when you bring a sample crate | Release the four pressure latches by holding them (1–4 or the mouse), crosswise: after one corner comes the opposite one, or the lid binds. Run the cutter round the thermal seal (hold SPACE, keep the blade depth in the green with W/S), peel it back, then lift the core out with SPACE while keeping the bubble level centred (A/D) before the core warms past −45 °C |
| Scanner | Med-Bay scanner bed | Steer the beam crosshair (mouse or WASD) onto the head, chest and abdomen markers as you breathe; match the sensor trace to the reference (A/D frequency, W/S gain); then confirm each reading (1/2/3 or click) in the moment it settles. The result is your full diagnostic |
| Wiring | Comm-Relay transceiver, EM shield | Drag each coloured wire to its matching terminal, or pick a wire and then its terminal with W/S and ENTER |

### Plants

The Bio-Dome is planted, not just shelved. Every hydroponic rack grows three tiers on rafts with net cups and rockwool plugs: butterhead lettuce (some red-leaf) and a little dwarf wheat at the bottom, basil and dwarf tomatoes in the middle, and flowers on top (zinnias, marigolds and nasturtiums). Flower troughs line the walls and there is a raised bed of dwarf sunflowers and wheat. The crew quarters have a potted orchid and a fern, and the Med-Bay has an orchid. Plants are built from curved, veined leaves, layered petals, stems and soil with perlite (`FMarsFloraBuilder`), grown fresh each session.

### Maintenance shaft and vent hatches (`AMarsVentHatch`)

Maintenance duct M-1 runs between the Bio-Dome and Storage & Comm: a tight crawlspace (crouch with C) of ribbed bays with floor grating over a cable trench, conduit, caged lamps and a fan unit at each end. Each end has a vent hatch in a lined sleeve through the wall, with hazard-striped bezels and a louvred grille that slides into the wall pocket.

- **Buttons on both sides.** One push-button panel is on the room wall beside the hatch and one is inside the shaft. Press E at either panel to open or close it. A safety sensor reopens a closing grille if you step into the opening. Lamps show green when closed and amber when open.
- **Breakdowns.** The panel prompt says what to do, and A.R.I.A. explains each breakdown the first time:

  | Breakdown | What happens | Fix (hold E at the panel) |
  |---|---|---|
  | Jammed actuator | The grille sticks part-open and the motor sparks. The first jam is scripted, on the third use; after that it's rare. | Manual release: 4.5 s, or 2 s carrying the torque wrench |
  | Airflow fault | The shaft fan stalls (the second time you go through, then now and then), and the hatch holds itself open to ventilate the duct. | Reset the fan breaker: 3 s |
  | Damaged grille | A round through the grille bends it, and it stays stuck where it was. | Work it free: 5.5 s, or 2.5 s with the torque wrench or the welder |

- **Something in the shaft.** The first time you crawl in after Sol 1 (or once the infection has a hold), the lights stutter and the creature is crouched at the far end, staring. Look away and it is closer; wait and it lunges. Its strike is psychosomatic shock: it can't wound you, but the shock stacks up. Shoot it and it comes apart. After the first ambush it only comes back now and then, when the infection is bad.

### A.R.I.A.'s one-time hints (`MarsHints`)

The first time a new situation happens, A.R.I.A. explains how to handle it and a short HINT line appears on the HUD:

- a round through the hull
- entering the maintenance shaft
- a jammed hatch, an airflow fault or a damaged grille
- the first psychosomatic strike
- the end of the first shaft ambush

Each situation is explained once per player profile, never again. The `MarsResetHints` console command brings them back.

### Security monitor (`UMarsCctvWidget`)

Pressing E at the CCTV bank opens a fullscreen CRT monitor: scanlines, a rolling bar, static on every camera switch, a REC lamp, the Sol and station time, and a motion line. Pick a camera on the clickable map or with 1–6 or A/D; ESC, E or TAB closes it.

CAM-01 Airlock · CAM-02 Corridor A (J-2) · CAM-03 Bio-Dome · CAM-04 Engineering · CAM-05 Exterior Pad (looking at the rover) · CAM-06 Xenolab.

As the infection worsens, switching cameras can catch the creature: standing still and staring into the lens, or darting across the frame. The motion line still reads NO MOVEMENT DETECTED.

### Two decks

The upper deck holds the Upper Bio-Dome (SEC-08), the Crew Lounge (SEC-09), A.R.I.A.'s core (SEC-10) and the Observation Deck (SEC-11). The roof catwalk is reached through the hatch in the core room, suit only. There are two ways up:

- **Stairwell S-1.** An open-riser steel stair from the lower deck to the upper landing.
- **Vent chute V-2** (`AMarsLadder`). From junction J-4, open the vent hatch (E), crouch through, and climb the caged ladder: walk into it to grab on, W climbs, S descends, A/D or walking out lets go. At the top, keep holding W to step over onto the upper floor, then open the top hatch into the Upper Bio-Dome. Going down, walk onto the ladder from the top.

### The base turns on you (`UMarsDirector`)

The station never becomes a safe, solved place. The director learns where you settle (time spent per room and how long it has been quiet) and turns that comfort against you, more often and harder as the campaign goes on. Something happens every few minutes: roughly every 7 minutes early on and every 2 minutes in the climax, sooner the more settled you are.

| Disturbance | What happens |
|---|---|
| Power reroute | The room you are in stutters and drops to dim amber emergency light for 45–110 s. A.R.I.A. apologises for load balancing… until later Sols, when she says it wasn't her |
| Light stutter | The lights in the room ahead flicker. No reason is ever given |
| Sounds in the room | Knocking inside the far wall, scraping behind the end bulkhead, or footsteps on the deck above |
| Equipment shift | A sample crate you set down is somewhere else in its room when you come back, or a locker you emptied and left open is shut |
| Hatch jam | A vent hatch you will reach later jams. Manual release, or the long way round |

Nothing happens on Sol 1, during suit training, while you sleep or outdoors. On Sol 2 only the light stutters and moved equipment occur; the rest start with the Isolation act (Sol 3). The same kind rarely happens twice in a row, and nothing fires within 20 s of a creature sighting. Ask A.R.I.A. about it ("the lights went out", "was that you?", "who closed my locker", "I heard footsteps upstairs"): she answers about the event you mean, in the room it happened. A fresh disturbance and a room you trust also raise the creature's pressure once the story has escalated.

### Claustrophobia (`UMarsClaustrophobiaComponent`)

How close the walls and ceiling are is measured all the time. The maintenance duct, the V-2 ladder chute, wreck crawl trunks and the rover cab all count as tight.

- **Dread** grows with how tight it is and how long you have been squeezed. How hard it hits depends on your state: panic, the infection stage and the base's tension all make you more susceptible. On the early Sols it is a mild squeeze; late in the campaign it can tip into panic.
- **What you notice.** Heartbeat and breathing get louder, other sounds muffle, the edges of your vision close in, the picture darkens a little and the field of view narrows by up to about 10°.
- **Steadying.** Stand still for a second and a half in a tight spot and you steady your breathing: dread drops to less than half, breathing slows and panic eases. A.R.I.A. explains this the first time it gets bad, and talks you down if you tell her you feel trapped.

### Wrecks (`AMarsWreck`)

Three spacecraft lie in the desert, each built as a chain of twisted hull sections (breach, corridors, holds, crew decks, crawl trunks, dead ends and a hot core room) with hanging cable, flickering emergency light and what is left of the crew.

| Wreck | When | What you need from her |
|---|---|---|
| KESTREL | Sol 6, west | The cipher core from the transmitter bay. The RTG is cracked |
| MERIDIAN | Sol 10, south | The waveguide and cryo-pump from the engine room. The reactor shield is split |
| TETHYS | Optional, east | The medical cache in the infirmary. Stay out of the leaking isotope tank room |

- **Before a run** the game saves a checkpoint, and A.R.I.A. warns you if the rover's readiness is below 60 %.
- **Taking the objective** (hold E) sets the wreck off: a power surge, emergency strobes, the core spikes, the corridor you came in by collapses (only once you are clear of it) and the creature wakes. There is always a second way out, a crawl trunk to a hull rupture marked by an orange mast.

### Radiation zones (`UMarsRadiationSystem`)

Cracked RTGs, reactor cores and activated debris are point sources on top of the planet's background dose. The dose falls off with distance, and every bulkhead between you and the source cuts it, so a wreck's layout is the shielding puzzle.

- **Levels:** background (below 0.5 mSv/h), elevated (0.5–3), high (3–10) and severe (above 10, where minutes count). A.R.I.A. calls out each step up and when you get clear.
- **Suit shield.** The suit's hydrogen-rich layer saturates under exposure; the visor line shows `RAD SHIELD %` once it starts to go. A strained shield lets more through, glitches the suit electronics and, at the end, embrittles the seals. The EVA rack resets it.
- **The rover cab** blocks part of it, less as the hull takes damage. Amifostine before a run roughly halves the damage for hours.

## Suit, rover and surface

- **MCP suit:** 100 % O2 at 30 kPa, LiOH CO2 scrubbing and a battery-powered heater. The battery drains twice as fast below −60 °C. If it dies outside, you get hypothermia. It recharges indoors.
- **RV-1 "Mule" tracked rover** (`AMarsTrackedRover`): skid-steered tracks whose links wrap tightly around the sprocket, road wheels and idler, five suspension bogies per side, and a chase camera or cab view (V). In the glass canopy you can see yourself seated, suited, hands on the yoke, which turns as you steer. The cockpit has toggles, a gear lever, lit buttons, breakers, gauges with live needles and screens. The drill rig is a boom and mast with the drill head on rails, a hydraulic ram, a spinning bit and dust at the face. It sounds like a drill: the hydraulic motor spins up as the boom lowers, the gearbox whines, and once the bit bites you hear rock crushing with every cutter pass, chips cracking off and a low rumble through the mast. The motor bogs down on harder layers and spins down when the arm folds away. Its battery charges on the vehicle bay pad and slowly from its solar panel, and drains faster in solar storms. It tops up your suit while you drive. The drive sound is a low hum, the soft roll of the tracks over sand and the odd relay click in the cab.
- **Rover upkeep** (`AMarsRoverServiceTerminal`): the left and right tracks, suspension, drill, battery and hull wear with use. Worn suspension makes the ride bouncier, wear on the tracks, suspension and battery costs extra power to drive, a worn battery holds up to 30 % less charge, a damaged hull lets more radiation into the cab, and the motor derates when it overheats (above 95 °C, until it cools below 80 °C). The cockpit shows an overall **READINESS** bar. To service it, park on the vehicle bay, get out and use the service terminal: tap E to pick a subsystem, hold E to work on it. A full overhaul of the tracks or hull plating uses one SPARE PARTS; without parts you can still field-adjust them part of the way. Suspension, drill and battery only take time.
- **Rover sites** (`ARoverTaskSite`): calibration gates complete when you drive through them. Seismic, drill and salvage sites need you to stop within about 25 m and hold R. Cores go into the rear cargo bay.
- **Physical cargo:** cores stay in the rover's rear cargo bay until you take them out. Walk to the back of the rover and press E at the cargo hatch. Heavy cores (ice and deep cores) are lifted out in both arms: you walk slower, can't sprint, and can't use weapons, tools, consumables or the inventory until you put them down (X sets them on the floor, where E picks them up again; E at the hatch stows them back in the rover). Light cargo goes straight into your inventory. A raw core must be sealed into a containment crate at the **packaging unit** (`AMarsPackagingUnit`, SEC-01 Airlock, hold E) before the Xeno Lab analyzer will take it. Crates carry hazard labels and their contents on a small screen. Saving while carrying puts everything back in the rover.
- **Samples and serum:** analysing a crated ice core in the Xeno Lab finds the dormant organism. Assaying a crated deep core characterises the agent and leaves a deep-core culture vial, which the bioprinter needs for the anti-parasitic serum.
- **Audio logs** (`AMarsAudioLog`): recorders at ALPHA, BETA, ARES-III and the crater. They play with subtitles and can be replayed from the pause menu.
- **Surface beacons** can be deployed with B. Story sites have their own beacons, shown on the compass.
- **Environment:** a day/night cycle, dust storms that build, peak and clear, and solar particle events.

## Feel and feedback

- **Weight.** The suit is heavy and the gravity is a third of Earth's. Strides are long. The head-bob is locked to your feet, so the head is at the bottom of its arc exactly when a boot lands, and each footfall dips the view a little, more when you sprint or carry a core. A slight roll leans toward the planted foot. Crouched steps are short and quiet.
- **Footsteps by surface.** Deck plate thumps with a faint ring. Regolith crunches. The maintenance duct booms like a sheet-metal box. Stair treads, landings and ladder rungs are open grating: a bright clang with the bars chattering. Wreck hulls give a low, dented clank under dust.
- **Landings.** Both boots hit about 30 ms apart, the floor answers in its own voice, and the suit's hip bearings creak as the weight settles. The head dips and nods in proportion to the fall. A real drop (from the upper deck rail, say) adds a short jolt.
- **Hands on hardware.** Every press gives a click and a small lean. Hatches, doors, crates and the rover take a heavy latch; panels and terminals a button tick. Four amber brackets snap in around the crosshair when something usable is under it and flash when you press. The prompt sits on a dark strip so it reads against white walls.
- **Transitions.** Climbing into RV-1 is a short blink, not a cut. Climbing out glides the camera from the rover down to your eyes beside the hatch. CCTV switches tear through static. Lying down on the bunk, the head sinks and tips over as the eyes close, and comes back up on waking.
- **Never trapped in a screen.** Hands-on tasks, the CCTV monitor, the A.R.I.A. terminal and the rec console don't pause the station. If something new happens while one is open (a solar storm warning, a radiation spike, a phantom closing in), it closes on its own, control comes back to you and the reason shows ("RADIATION SPIKE - 60 mSv/h  //  YOU PULL BACK FROM THE PANEL"). An interrupted task counts as cancelled and can be started again. A storm that was already raging when you opened the screen doesn't count.
- **The station breathes.** Indoors you hear the wind on the hull, faint until a dust storm builds; gusts make the frame creak somewhere in the module, and the lights sag very slightly with them. Cold nights groan. The hum, the fans, the ticks in the ducts, your breathing and your heart (louder in tight spaces and under panic) sit under all of it.

## A.R.I.A.

- **Talk (T).** A comm terminal opens on the right; the station keeps running. Type anything and press ENTER. TAB cycles suggested questions ("What should I do next?", "Are we alone in here?", "Tell me a joke."). A.R.I.A. answers on screen and out loud. It also works from the rover cab.
- **Personality.** HUMOUR and HONESTY, 0–100 %, in Settings → Gameplay or by saying "humour 30%" / "set honesty to 100". High honesty means blunt news about your health; it never lies about oxygen, pressure, breaches or stage 4.
- **Knowledge.** Your vitals, the station, the rover, the current objective (ask for a hint), Dr. Miller's background, and the story only as far as you have reached it.
- **Earth archive.** Ask about spaceflight history ("tell me about Apollo 13", "who was Gagarin", "has anyone ever been this alone?", "inspire me") and A.R.I.A. tells real stories: Gagarin, Tereshkova, Leonov's spacewalk, Gemini 8, Apollo 8, 11 and 13, Skylab 4, Salyut 7, Krikalev, Polyakov's 437 days on Mir, Mir's 1997 fire and collision, Scott Kelly's year, Chris Hadfield, Mars-500 and Shackleton's Endurance. "Tell me more" continues through the archive.
- **Morale support.** When stress, fatigue, bad air, a breach, infection or long silence weigh on you, A.R.I.A. speaks up on her own with a short historical parallel and a practical next step (at most every 7 minutes on Normal chatter, every 5 on Verbose, never on Minimal). Tell her you're scared or lonely and she sometimes answers the same way.
- **Offline / online.** By default a local dialogue core answers, entirely on your PC. An optional online mode (your own API key) allows fully free conversation. See [ARIA-Integration.md](ARIA-Integration.md).
- **Quick replies.** Three chips above the input line, on F1–F3 or a click: STATION (operations), ARCHIVE (spaceflight history) and PLAYFUL. Each offers a fresh line after you use it.
- **Banter.** Flirt with her and she flirts back: witty, warm and a little more affectionate the more you two talk like that ("I'd blush if I had a face"). She keeps it to romance and banter, never anything explicit, and during a breach, low oxygen, stage 3–4 or a solar storm she parks it and gets you safe first.
- **Casual talk.** "How you doing?", "what's good", "wyd", "how you talking?" all land: she answers like a person, smooth, sharp and a little playful.
- **Voice.** By default a rich, warm, confident feminine voice: lower and fuller in the chest, a little breathy, relaxed in rhythm, every sentence with its own intonation, mixed as if she is in the room with you. You can switch to the clear male voice or the classic synth, change the speed and set CHATTER: Minimal (story, alarms, replies), Normal (adds off-nominal status every 4 min, never a repeat) or Verbose.

## Story extras

- **Personnel file.** Pause menu → PERSONNEL FILE: Dr. Miller's record. The Directorate's annotation stays encrypted until you read the decrypted file on Sol 10.
- **Mission log.** Pause menu → MISSION LOG: every objective done so far, by Sol, with the current one highlighted; the expedition record (RV-1, the wreck sites, the cores analysed, the upper deck); recovered data and audio logs; and the personal things you have read. W/S or the wheel scrolls.
- **Keepsakes** (`AMarsKeepsake`). In SEC-07, at the head of your bunk: Mom's handwritten letter on your footlocker, and June's crayon drawing (printed from Ruth's mail) taped to the wall above it. Reading them steadies you; the panic eases, at most once every couple of minutes, and A.R.I.A. answers the first time. In the Med-Bay, a clipboard by the medical database holds form MD-7B, the "crew health baseline" blood-draw consent you signed at the pre-flight medical, with Study ES-4 in the small print.
- **Whispers.** The phantom's whispers are his own guilt: they start with his name and, as the disease deepens, find their way back to the greenhouse fire that killed his father.
- **Epilogue.** After the Sol 12 transmission, nine pages tell what happened next (the file, the hearings, the ARES-VI rescue flight, Miller's last 214 sols, Portland, the organism, A.R.I.A.'s final log entry). The RTG choice, the serum and A.R.I.A.'s humour setting change it. Then CONTINUE - FREE ROAM. See [Lore.md](Lore.md).

## Items

Glock-18 and 9×19 mm rounds · weld/sealant gun and sealant cartridges · torque wrench · radiation dosimeter · O2 canister · methylene blue cartridge · potassium iodide pills · Neuro-Antitoxin · Amifostine · water pouch · food ration · Chlorella paste · regolith and rock samples · bio-agent culture · quantum transistor · spare parts · surface beacon · ice core sample · deep core sample · anti-parasitic serum.

New item types are shown in an inspect view the first time you pick them up. This can be turned off under Settings → Gameplay.

## Saving

| | |
|---|---|
| Automatic | Shortly after the opening shuttle departs, then every 240 s while inside a pressurised module and not in Stage 4 |
| Manual | MISSION LOG terminals |
| Saved state | Biometrics, suit, inventory, all modules and stations, story step, recovered logs, collected pickups |
| Loading | CONTINUE (main menu), LOAD LAST SAVE (pause menu), or the end-of-mission menu |

## Settings

Tabs: **Controls** (rebind any key), **Camera** (sensitivity, invert Y, smoothing, head-bob, weapon sway, FOV), **Audio** (master, SFX, ambience, A.R.I.A. voice volume, music, subtitles, A.R.I.A. voice type, speech speed and chatter), **Display** (window mode, resolution, V-Sync, frame limit, render quality, shadow quality), and **Gameplay** (inspect new items on pickup, A.R.I.A. humour and honesty).

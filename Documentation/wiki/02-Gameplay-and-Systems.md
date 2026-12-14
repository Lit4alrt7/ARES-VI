# Gameplay & Systems

![RV-1 on the vehicle bay](https://raw.githubusercontent.com/Lit4alrt7/ARES-VI/main/Documentation/media/rover-orbit.gif)

First person, Mars gravity (0.38 g), a PS1-era look. Everything below is **in the build** unless it says otherwise. Exact tuning values are in [Gameplay.md](https://github.com/Lit4alrt7/ARES-VI/blob/main/Documentation/Gameplay.md).

- [A Sol at Ares-IV](#a-sol-at-ares-iv)
- [The station: two floors and a roof](#the-station-two-floors-and-a-roof)
- [Ventilation shafts](#ventilation-shafts)
- [RV-1 "Mule" tracked rover](#rv-1-mule-tracked-rover)
- [Daily tasks](#daily-tasks)
- [The security monitor](#the-security-monitor)
- [The creature](#the-creature)
- [Wreck expeditions](#wreck-expeditions)
- [Body and habitat](#body-and-habitat)
- [A.R.I.A.](#aria)

---

## A Sol at Ares-IV

Game time runs at 60×: one real second is one station minute, so a full Sol is 24 real minutes if you never sleep. A typical Sol:

1. **Morning.** Check yourself on the Med-Bay scanner, take what the stage calls for, drink, eat.
2. **Routine.** Water the plants, run on the exercise rig, tend the upper Bio-Dome's oxygen garden (once a Sol: more oxygen, less CO2, less stress).
3. **The day's objectives.** Shown on the card at the top right, with floor chevrons and an on-screen marker to follow (**N** toggles them).
4. **A rover run** on most Sols from Sol 2: drill, deploy a sensor, salvage, bring the cargo home.
5. **Sleep.** The bunk in SEC-07 refuses you until the day's work is done, unless fatigue is above 90 %. The rest terminal skips up to four hours at a time.

## The station: two floors and a roof

![The Observation Deck](https://raw.githubusercontent.com/Lit4alrt7/ARES-VI/main/Documentation/media/observation-deck.jpg)

**Floor 1** is a closed ring of seven modules and four junctions:

| Module | What you do there |
|---|---|
| SEC-01 Airlock & Decon | Cycle the airlock, scrub dust off, seal rover cores into crates at the packaging unit |
| SEC-02 EVA Prep | Put on or stow the suit |
| SEC-03 Bio-Dome | Hydroponic racks, flower troughs, water dispenser, Chlorella harvester, the entrance to duct M-1 |
| SEC-04 Xenobiology Lab | Unpack crates in the glovebox, run the analyzer and microscope |
| SEC-05 Med-Bay | Scanner bed, bioprinter, medical database, a Mission Log terminal |
| SEC-06 Storage & Comm-Relay | Supply lockers, the RTG and power routing, comm-relay, dish alignment, food locker |
| SEC-07 Crew Quarters | Bunk, rest terminal, CCTV bank, exercise rig, rec console with mail from Earth |

**Floor 2**, up the stairwell or the fixed ladders:

| Room | What you do there |
|---|---|
| Observation Deck | A scanner behind the panoramic window with three pages: weather, the horizon (it marks unexplored sites for the rover) and alerts |
| A.R.I.A. Core | Talk to A.R.I.A. face to face, or listen on the deep-space band: Earth chatter, Directorate traffic, old Ares-III fragments |
| Upper Bio-Dome | The oxygen garden |
| Crew Lounge | The previous tenant's personal log terminal |

**The roof.** A hatch from the A.R.I.A. Core opens onto the roof catwalk (suit required). Storms knock out the weather mast, which blinds the Observation Deck, and the relay panel, which deafens A.R.I.A.'s receiver. Both stay down until you go up and fix them.

## Ventilation shafts

![Something in the Bio-Dome vent](https://raw.githubusercontent.com/Lit4alrt7/ARES-VI/main/Documentation/screenshots/vent-crawler.png)

Maintenance duct **M-1** connects the Bio-Dome to Storage & Comm. It's a crawlspace (crouch with **C**) of ribbed bays over a cable trench, with caged lamps and a fan unit at each end.

- **Buttons on both sides.** Each end has a vent hatch with one push-button panel on the room wall and one inside the shaft. **E** at either panel opens or closes the grille. A safety sensor reopens a closing grille if you're in the way. Green lamp: closed. Amber: open.
- **Breakdowns,** fixed by holding **E** at the panel:

  | Breakdown | What happens | Fix |
  |---|---|---|
  | Jammed actuator | The grille sticks part-open and sparks (scripted the third time you use it, rare after that) | Manual release, 4.5 s (2 s with the torque wrench) |
  | Airflow fault | The shaft fan stalls and the hatch holds itself open to ventilate | Reset the fan breaker, 3 s |
  | Damaged grille | A round through the grille bends it in place | Work it free, 5.5 s (2.5 s with the torque wrench or welder) |

- **The ambush.** The first time you crawl in after Sol 1, the lights stutter and something is crouched at the far end. Look away and it's closer. Wait and it lunges. After that it only comes back now and then, when the infection is bad.
- **One-time tutorials.** The first jam, airflow fault, damaged grille, shaft entry and ambush each get one short explanation from A.R.I.A. and a HINT line. Never twice per profile.

## RV-1 "Mule" tracked rover

| | |
|---|---|
| ![Driving](https://raw.githubusercontent.com/Lit4alrt7/ARES-VI/main/Documentation/media/rover-drive.gif) | ![Drilling](https://raw.githubusercontent.com/Lit4alrt7/ARES-VI/main/Documentation/media/rover-drill.gif) |
| ![The cab](https://raw.githubusercontent.com/Lit4alrt7/ARES-VI/main/Documentation/media/rover-cab.jpg) | ![Docked](https://raw.githubusercontent.com/Lit4alrt7/ARES-VI/main/Documentation/media/rover-bay.jpg) |

- **Tracks.** Every tread link travels around the sprocket and idler in step with that track's speed, and the road wheels spin to match. Five sprung road wheels per side ride over rocks. Skid steering: **A/D** counter-rotate the tracks, and the rover pivots on the spot when stopped. Slopes over about 30° lose traction.
- **Inside.** **V** switches to the cab: you can see yourself in the seat, hands on the yoke, with live gauges, an inclinometer, a storm radar, battery, cabin O2 and the sample store on the dash.
- **Tool arm.** Stop within about 25 m of a marked site and hold **R**: the drill rig lowers on its rails and cuts a core, or the arm deploys a seismic package or a salvage claw.
- **Power and air.** A 24 kWh battery drains with motor load and recharges on the vehicle bay pad. The cabin O2 reserve tops up your suit while you drive.
- **Wear and service.** Left tread, right tread, suspension, drill, battery and hull all wear with use. The service terminal at the vehicle bay puts them right. Before a long expedition, A.R.I.A. warns you if RV-1 is below 60 % readiness.
- **Physical cargo.** Cores stay in the rear cargo bay. At the back of the rover, **E** opens the hatch and you lift a heavy core out **in both arms**: slower walking, no sprinting, no weapons or tools. **X** sets it down. Seal it into a labelled containment crate at the packaging unit in SEC-01 (hold **E**), then carry the crate to the Xeno Lab, where you unpack it in the glovebox.

## Daily tasks

Six jobs open a short hands-on screen instead of a hold-**E** bar. **Esc** abandons a task and nothing is used up until it succeeds.

![Watering](https://raw.githubusercontent.com/Lit4alrt7/ARES-VI/main/Documentation/media/minigame-watering.gif)

| Task | Where | What you do |
|---|---|---|
| **Watering** | Hydroponics, with the watering can | Tilt the can over four pots. A steady stream waters best, a gush washes the soil out. Keep every pot in the green band |
| **Running** | Exercise rig | Stride on the beat (A/D), set the belt speed (W/S), hold your heart rate in the cardio zone |
| **Synthesis** | Bioprinter, for every medicine | Dose three reagents to the recipe ratio, keep the reactor's temperature and pressure in the green, time three cycles |
| **Unpacking** | Xeno Lab glovebox | Release the four latches crosswise, cut the thermal seal, lift the core out level before it warms |
| **Scanner** | Med-Bay scanner bed | Steer the beam onto head, chest and abdomen, match the sensor trace, confirm each reading |
| **Wiring** | Comm-relay transceiver, EM shield | Connect each wire to the terminal of its colour |

## The security monitor

![The CCTV monitor](https://raw.githubusercontent.com/Lit4alrt7/ARES-VI/main/Documentation/media/cctv-monitor.jpg)

Six cameras feed the bank in the crew quarters. Press **E** for the fullscreen CRT monitor: scanlines, a rolling bar, static on every switch, a REC lamp, the Sol and station time, and a motion line.

**1–6** or **A/D** switch cameras, or click the map. **Esc**, **E** or **Tab** closes it.

CAM-01 Airlock · CAM-02 Corridor A (J-2) · CAM-03 Bio-Dome · CAM-04 Engineering · CAM-05 Exterior Pad · CAM-06 Xenolab

When the infection is bad, switching cameras can catch the creature standing still and staring into the lens, or crossing the frame. The motion line still says **NO MOVEMENT DETECTED**.

## The creature

Encounters are driven by a threat value: how far you've let your body go (untreated symptoms, missed medication, sleep, oxygen), how far the story has escalated, your radiation stress and panic, and whether you're inside a wreck. Above a threshold it **will** come, more often as the threat rises.

| Where | What it does |
|---|---|
| Ceiling vents | Crawls out and drops to the floor |
| Behind you | Stalks. It only moves when you're not looking, then lunges |
| Hatch edges | Peeks around a corner and pulls back |
| CCTV | Appears on a feed A.R.I.A. reports as empty |
| On the road | Stands in front of the rover and vanishes as you close in |
| Beside the rover | Stands just beyond RV-1 on the far side from you, watching, and is gone when you look straight at it |
| Bulkheads | Knocks from the other side |
| Inside wrecks | Lurks, and comes much more often |

Its strikes are psychosomatic: a heart-rate spike, tunnel vision, a stamina crash and real health loss. You can shoot it, and it comes apart in ash and static, but the bullet keeps going until it hits the pressure hull. The breach whistles, strobes red and bleeds air until you weld it shut (**2**).

![The round went through](https://raw.githubusercontent.com/Lit4alrt7/ARES-VI/main/Documentation/screenshots/hull-breach.png)

*In development (v0.3.0): the creature's voice ("You left them there." "You won't make it." "It wasn't worth it." "There is no forgiveness for you."), night scenes in the bunk and flashback cutscenes. See [Lore & Story](01-Lore-and-Story.md#the-creature).*

## Wreck expeditions

**In the build from v0.2.1.** All three crash sites, their beacons and objectives are in the map.

- **KESTREL** (Sol 6), **MERIDIAN** (Sol 10) and the optional **TETHYS** (from Sol 7). Drive out, check in at the beacon, go inside on foot.
- **Radiation as a dose.** Each wreck has a source: a cracked RTG, a split reactor shield, a leaking isotope tank. Bulkheads between you and the source cut the dose. The rover's hull shields you too, and shields less as it takes damage.
- **No way back.** The way you came in collapses behind you. A.R.I.A. points you to another route and an orange mast marks the exit.
- **Claustrophobia.** Tight trunks, dead or flickering lamps, debris piles, and the creature, which comes far more often in here, and more again as your dose climbs.
- **Before you go,** the game checkpoints and A.R.I.A. checks RV-1's readiness.

## Feel, keepsakes and the log

- **What's underfoot.** Deck plate, regolith, the duct, stair grating and wreck hulls each sound different; crouching is quieter, sprinting and carrying louder, and ladder rungs clank.
- **The suit has weight.** The camera bobs with your stride and sways a little. Drops in 0.38 g land with a dip, a nod and two boots hitting the floor.
- **Feedback.** Anything you can use gets amber focus brackets that snap tight on **E**. Switches click, levers clunk.
- **You can't get trapped.** A storm, a radiation spike or the creature pulls you out of a terminal, task or the CCTV cleanly, with your controls back.
- **The station won't stay safe.** Settle into one room and the base turns on it: power sheds, lights stutter, something knocks inside the wall, a hatch you rely on jams.
- **Tight spaces close in.** Ducts, wreck trunks, the airlock and the rover cab narrow your view and quicken your breathing. Stand still to steady it.
- **Keepsakes.** Mom's letter on the footlocker at the head of your bunk, June's drawing above it, the MD-7B consent form in the Med-Bay. Read the first two when the nights get bad.
- **Mission log.** Pause → **MISSION LOG**: objectives by Sol, your expedition record, recovered logs and the keepsakes you've read.

## Body and habitat

- **Your body** tracks radiation dose, CO2, methaemoglobin from perchlorate dust, oxygen saturation, an organism's bio-load, hydration, nutrition, stamina, fatigue and panic. They push you through four disease stages, and the HUD won't tell you which one you're in. The Med-Bay scanner will.
- **Every module** simulates pressure, heat against −80 °C nights, seals that crack in the cold, CO2, and hull integrity. Bullet holes and breaches leak. Life support repressurises.
- **Power** comes from one RTG, routed at the grid terminal. On Sol 9 you choose where it goes.

## A.R.I.A.

Press **T** and type. A.R.I.A. answers on screen and aloud, knows your vitals, the station, the rover and the story as far as you've reached it, and gives hints when asked. It tells real spaceflight history when you need courage, speaks up on its own when stress, bad air or long silence weigh on you, and has **humour** and **honesty** settings from 0 to 100 %. It runs offline by default. Details: [ARIA-Integration.md](https://github.com/Lit4alrt7/ARES-VI/blob/main/Documentation/ARIA-Integration.md).

---

← [Lore & Story](01-Lore-and-Story.md) · Next: **[Project Details →](03-Project-Details.md)**

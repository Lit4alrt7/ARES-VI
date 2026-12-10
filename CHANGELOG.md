# Changelog

What changed in each playable release of ARES-VI. Downloads: [Releases](https://github.com/Lit4alrt7/ARES-VI/releases).

## v0.2.1 (11 December 2026)

The wreck sites are in the map, so the campaign plays past Sol 6. This build also adds a game-feel pass, a station that fights back, and the first teaser.

**Fixed**

- **Sol 6 no longer stops the story.** The KESTREL, MERIDIAN and TETHYS crash sites, their beacons and objectives are in the map. "Drive west to the KESTREL crash site" completes, and the cipher core, the escape and the "OUT OF KESTREL" checkpoint follow.
- Ladders to the upper deck: the safety cage is real size now, so its hoops no longer cut through your head and sweep across the camera while you climb or step off at the top.
- Station models and props rebuilt or corrected in several modules.

**Game feel**

- Footsteps by surface: deck plate, regolith, the maintenance duct, stair grating and wreck hulls each sound different. Crouching is quieter, sprinting and carrying are louder. Ladder rungs clank as you climb.
- The heavy suit has weight: stride-locked camera bob and sway, and landings in 0.38 g with a dip, a nod and a two-boot thud scaled by the fall.
- Interaction feedback: amber focus brackets on anything usable that snap tight on **E**; switches click, levers and hatches clunk, push-buttons tick.
- Smoother hand-offs: the rover fades in when you board and blends back to your eyes when you climb out; you wake from the bunk with your controls back.

**Never stuck in a screen**

- If a solar storm starts, the radiation dose spikes or the creature comes for you while you're at a task, the CCTV, A.R.I.A.'s terminal or the rec console, the game pulls you back out cleanly, restores your controls and tells you why.

**Atmosphere**

- Wind on the hull indoors, rising with dust storms; storms make the hull creak and groan; module lights sag subtly under a storm.
- The station's base director learns where you settle and turns it against you: power reroutes, stuttering lights, knocking inside walls, footsteps above, objects that moved, a jammed hatch.
- Claustrophobia: tight spaces (ducts, wreck trunks, the airlock, the rover cab) narrow the view and quicken your breathing; standing still steadies it.
- The creature's whispers grow with the disease stage.

**Story and UI**

- Keepsakes: a letter from his mother on the footlocker at the head of the bunk, his niece's drawing above it, and the consent form MD-7B on a clipboard in the Med-Bay. Reading the first two steadies your breathing.
- **MISSION LOG** in the pause menu: objectives by Sol, the expedition record, recovered audio logs and keepsakes, with scrolling.
- **Shadow quality** has its own row under Settings → Display.
- One-time A.R.I.A. hints for the new systems.

**Showcase and release tooling**

- A 37-second gameplay teaser (`ARES-VI-Teaser.mp4`, attached to the release) and a new gameplay GIF in the README.
- Every release now ships with a web-seeded `.torrent` and `MAGNET.txt` next to the zip and `SHA256SUMS.txt`.
- `Capture-Media.ps1` records smooth 24 fps clips (`-AutoClip` with a fixed time step); `Build-Trailer.ps1` cuts the GIF, thumbnail and teaser; `New-Torrent.ps1` makes the torrent.

**Known issues**

- Not code-signed: SmartScreen asks you to confirm the first launch.
- The walk-through routes inside MERIDIAN (Sol 10) and TETHYS (optional) are built and reachable but still need human playtests.
- The full 12-Sol campaign hasn't been played end to end in one sitting yet. Feedback is welcome through the issue forms.

## v0.2.0 (30 November 2026)

The 12-Sol campaign build.

- 12 Sols in four acts, sleep gating, the RTG choice, a nine-page epilogue and free roam.
- The two-floor station: Observation Deck, A.R.I.A. Core, Upper Bio-Dome, Crew Lounge, roof access, maintenance duct M-1 with two-sided vent hatches.
- RV-1 tracked rover with a drill rig, physical cargo and crating, the fullscreen CCTV monitor, six hands-on tasks and one-time hints.
- Windows packaging with `VERSION.txt` and SHA-256 checksums.
- Known issue: the story stopped at Sol 6 because the wreck sites weren't in the map (fixed in v0.2.1).

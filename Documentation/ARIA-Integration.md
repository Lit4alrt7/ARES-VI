# A.R.I.A. integration

A.R.I.A. (Automated Research & Infrastructure Assistant) is the station computer and the only voice the player hears. It has two registers:

- **Station reports** are terse and instrument-bound: breaches, decompression, gunfire, vitals.
- **Conversation** happens at the crew terminal (**T**). There A.R.I.A. is a dry, deadpan, loyal companion whose humour and honesty the player can adjust.

Either way it only trusts its sensors, and its sensors always count one occupant.

## Voice

`UAriaVoiceComponent` turns every line into clear speech.

1. `MarsSpeech::Render` (`Audio/MarsSpeechEngine.cpp`) sends the line to the Windows speech API (SAPI 5), using the English voices that ship with Windows: David, Zira and Mark. It renders the line to PCM in memory on a worker thread. No audio files are shipped and no voice is cloned.
2. **Human delivery** (`FMarsSpeechRequest::Expressiveness`: 1 for A.R.I.A.'s warm voice, 0.7 for the male profile, 0.6 for crew logs) works around how flat the stock voices are:
   - **Prosody markup** (`MarsSpeech::BuildProsodyXml`). Each sentence gets its own SAPI `<pitch>`/`<rate>` shape. A long answer starts a touch brighter and settles lower. Yes/no questions rise over their last two words, wh-questions lift slightly, and statements fall and lengthen on the last word. Exclamations are a little higher and quicker, and short reactions ("Okay.", "Still yes.") land slower. One natural intensifier per sentence ("never", "really", "love", "home") may get `<emph>`. Pauses are jittered: commas 35–95 ms, sentence gaps 110–280 ms (longer after questions and one-word lines), "..." becomes a 260–380 ms thinking pause, and a spoken dash becomes a short beat. The last of several sentences trails off a little softer.
   - **Audio humanizer** (`MarsSpeech::Humanize`, on the rendered PCM). It adds a soft inhale before about half the lines and in most sentence gaps (band-limited air with a throat resonance, cut off as the next word starts), a little breathy air riding the voice, and a slow random pitch drift of about ±12 cents so she never sits dead flat.
   - **Depth and breathiness** (`FMarsSpeechRequest::Depth` / `Breathiness`). Depth plays the rendered voice up to 6 % slower, which lowers the whole vocal tract (formants and pitch together, a fuller chest) and relaxes the cadence. Breathiness adds more air on the voice.
   - `MarsVoiceSamples` (console) writes before/after WAVs of five sample lines to `Saved/VoiceSamples` so the difference can be heard outside the game.
3. The PCM plays through `UMarsProceduralSynth::QueueSpeechPCM`, so it follows the **A.R.I.A. voice** volume. The default feminine profile is rich, warm and confident (Zira, pitch -3, one step slower, Depth 0.6, Breathiness 0.5). It is mixed as a voice in the room: no radio band-limit or squelch, a gentler high-pass that keeps the chest, about +4 dB of low-mid body below 330 Hz, the sibilant top softened above 6.2 kHz, and faint early reflections (11–41 ms taps). The clear male profile keeps a light comm tint; the crew audio logs get a stronger one.
4. Lines are queued one at a time:
   - The same line is never repeated within 45 s.
   - Routine status never waits in a queue.
   - Replies to the player and alarms interrupt routine speech.
5. Text is prepared for speech before rendering. Units are spelled out ("kPa" becomes "kilopascals"), station shorthand is expanded, and all-caps alarms are calmed to normal case so they aren't shouted.

The old formant "robot" voice is kept as the **Classic synth** option. It's also the automatic fallback when no English Windows voice is installed or the platform isn't Windows. The beat bed that used to play under every line now only plays with the classic synth.

### Settings

These are under **Settings → Audio** and **Settings → Gameplay**:

| Setting | Values | Effect |
|---|---|---|
| A.R.I.A. voice type | Female (warm, default) · Male (clear) · Classic synth · Off (text only) | Which voice speaks. Older settings move to the warm female voice once (setting key `AriaVoiceProfile`) |
| A.R.I.A. speech speed | Slow … Fast | Speech rate |
| A.R.I.A. chatter | Minimal · Normal · Verbose | **Minimal**: story lines, alarms and replies only. **Normal** (default): adds a status update every 4 min, only when something is off-nominal and has changed. **Verbose**: the old behaviour, a status report every 2 min |
| A.R.I.A. humour / honesty | 0–100 % | Personality settings, also changeable by talking to A.R.I.A. |

## Conversation terminal (T)

**T** opens a comm panel on the right of the screen. It also works from the rover cab. The station keeps running while it is open.

- Type anything and press **Enter** to send.
- **Tab** cycles through suggested questions, **Up** recalls your last line, **PgUp/PgDn** scrolls and **Esc** closes.
- **Quick replies:** three chips above the input line - **F1 STATION** (operations), **F2 ARCHIVE** (spaceflight history), **F3 PLAYFUL** (flirt and banter). Press the key or click the chip (the terminal shows the mouse cursor) to send its line; each chip then offers a new one.
- A.R.I.A. answers on screen and out loud.
- "humour 40%" or "set honesty to 100" changes the personality setting immediately, and A.R.I.A. acknowledges it in character.

### Personality settings

| Setting | Range | Behaviour |
|---|---|---|
| Humour | 0–20 % | No jokes |
| Humour | 21–60 % | An occasional dry remark |
| Humour | 61–85 % | A dry joke in most replies (default 65 %) |
| Humour | 86–100 % | Relentless deadpan, but never at the expense of a safety instruction |
| Honesty | 90–100 % | Blunt and complete, including bad news (default 90 %) |
| Honesty | 60–89 % | Truthful but tactful |
| Honesty | below 60 % | May soften or decline to share unpleasant facts. Never misstates pressure, oxygen, breaches or stage 4 |

### Online mode (with an API key)

This is the mode where A.R.I.A. really talks like a person. To turn it on, double-click `Scripts\Enable-AriaUplink.bat`, paste your Anthropic API key and restart the game. The script stores the key in your Windows user environment variable `ANTHROPIC_API_KEY`, never in the game files. `-Remove` takes it out again. The terminal header then reads **LINK: UPLINK CORE**.

When the `ANTHROPIC_API_KEY` environment variable is set, replies come from the online service through the HTTP client in `AI/` (`SendConversation`). Typed lines and the live context below are sent to that service only in this mode.

- **System prompt.** It is static and sent as one cached block (`cache_control: ephemeral`). It holds A.R.I.A.'s persona, her warm feminine voice, the rules for flirting back (playful and affectionate, PG-13 at most, never jealous or manipulative, safety first) and the humour/honesty rules. It also holds the perception rules (no hallucinations on its sensors, one occupant, gunfire is crew-caused) and the spoiler policy. Background from `MarsLore::ConversationBackground()` is included too: the station, Miller's life, A.R.I.A.'s record, Ares-III and the controls.
- **Each user turn** carries the live context and what the player typed:
  - `<live_state>`: Sol and time, weather, act, current objective, location, vitals, suit, station, breaches, RTG route, rover, recent gunfire and the current humour and honesty.
  - `<story_so_far>`: every A.R.I.A. line from the story beats completed so far. It is rebuilt from campaign progress, so it survives save and load.
  - `<crew_says>`: what the player typed.
- **Spoiler policy.** A.R.I.A. only knows plot facts that appear in `<story_so_far>`. Anything later is "encrypted" or "still being worked on".
- **History.** It is append-only. Earlier assistant turns are sent back as plain text, with no thinking blocks. After 24 messages the oldest exchange is dropped.
- **Request settings.** Model, effort and timeout come from the A.R.I.A. client section of `Config/DefaultGame.ini`. Effort `low` keeps replies quick. Token usage, including cache reads and writes, is logged as `A.R.I.A. uplink usage`.
- **Failures.** Any failure (no key, HTTP error, refusal or timeout) falls back to the local core for that reply. The unanswered turn is removed from the history.
- **Real-world distress.** The prompt asks A.R.I.A. to step out of character briefly and point to real help if the person typing seems to be in genuine distress.

### Offline mode (default, no key)

Release builds and friends' copies have no key, so the local conversation core answers: `FAriaDialogueCore` in `AI/AriaDialogueCore.cpp`. It runs entirely on your PC, and it is built to feel like talking to someone:

- **Forgiving input.** Casual typing, slang and typos are normalised ("how r u", "whats ur name", "im kinda scared tbh", "idk").
- **Topic scoring.** About 55 topics, including spaceflight history, are scored by weighted phrases, so the most specific topic wins instead of the first keyword. "What do you think about the Directorate" is about the Directorate.
- **Conversation memory.**
  - It understands follow-ups: "why?", "tell me more", "another", "and you?", and "yes"/"no" to questions A.R.I.A. just asked (a joke, a story, "did you sleep?", "have you taken your meds?").
  - It remembers the name the player asks to be called, their mood and things they like.
  - It notices when the player comes back after a while.
- **Feelings.** Fear, sadness, loneliness, anger, boredom, tiredness and sickness are answered like a friend would, using the live numbers ("your heart's only at 68, so some part of you knows you're safe"). Real-world distress gets an out-of-character pointer to real help.
- **Variety.** Several phrasings per topic, never the same one twice in a row. Facts that build on each other (who A.R.I.A. is, who Miller is, family news, Mars facts) come in order, and "tell me more" continues them.
- **Unknown input.** It gets a reflective, human answer ("I want to go outside" → "Why do you want to go outside?") instead of a list of commands.
- **Live data.** Vitals, objective, station, rover, weather and story progress are woven in, with spoiler gating.
- **Typing delay.** Replies arrive after a short delay that grows with the reply length, and are spoken like any other line.
- **Earth archive.** Seventeen short, real stories from spaceflight and exploration history (Gagarin, Tereshkova, Leonov, Gemini 8, Apollo 8/11/13, Skylab 4, Salyut 7, Krikalev, Polyakov, Mir 1997, Scott Kelly, Hadfield, Mars-500, Shackleton's Endurance, the ISS). Naming a mission or person picks that story (the longest matching key wins, so "first man on the moon" is Apollo 11, not Gagarin). "Tell me more" walks on through the archive. Feelings replies for fear, loneliness, sadness, tiredness, anger and boredom carry a short historical parallel every other time, slotted in before any closing question. Every entry is paraphrased from the historical record; the only quoted word is Gagarin's "Poyekhali".
- **Banter.** Flirting, compliments and teasing ("your voice is lovely", "do you like me?", "dinner when we get out of here?", "how cute am I?", "goodnight, beautiful") get playful, warm, witty replies with a little affectionate poise (`FAriaDialogueCore::AnswerFlirt`), grouped by what was said: her voice, looks, a date, thinking of you, charm, something sweet, a hug or kiss, a crush or proposal. A **rapport** score (0–10) rises with flirting and kindness and drops with insults; general flirting gets warmer across three tiers as it rises. Two firm rules: anything explicit gets a good-humoured deflection ("Banter, yes. The rest stays in your imagination."), and during a breach, low SpO2, stage 3–4, a solar storm or low suit O2 she parks it ("Flirt later. Breathe now."). "Why?" and "tell me more" follow up on banter too.
- **Casual talk.** Slang and dropped letters are understood ("how you doin", "wyd", "hbu", "whatcha", "what's good"). "How you doing?" gets a relaxed, confident answer, and "how you talking?" / "why you talking like that?" gets her teasing back about her own voice ("Low and slow, so you'd actually listen. Is it working?").
- **One-time hints** (`MarsHints`, `UAriaSubsystem::SayHint`). The first time something new happens (a round through the hull, the maintenance shaft, a jammed or broken vent hatch, the first psychosomatic strike, the shaft ambush, rising radiation, the first wreck and its collapse, a bad squeeze in a tight space, a worn rover at the service bay) she explains how to handle it, ahead of routine chatter, with a HINT line on the HUD. Once per player profile. Where she already has a scripted line for the moment (inside a wreck), only the HUD line appears, so she never says the same thing twice.
- **Expeditions and the base acting up.** Four topics read live state:
  - *Wrecks:* inside one, which section you are in, whether you have the objective yet, the dose rate and the way out ("which way out?" is answered straight away). Outside, the KESTREL, MERIDIAN and TETHYS briefings in order, then the pre-run checklist with the rover's current readiness, the collapse warning and the Salyut 7 parallel; "tell me more" walks through them.
  - *Radiation:* the dose rate, level, total dose and suit shield, with advice (bulkheads, time, the EVA rack, amifostine) or, at background levels, a fact (Mars's daily dose, the Apollo light flashes).
  - *Tight spaces:* if you are squeezed right now, she talks you through steadying your breathing (with the Leonov airlock story); otherwise general advice.
  - *Disturbances:* she keeps the last five minutes of `UMarsDirector` events and answers about the one you mean ("the lights went out" → a reroute, "they flickered" → a stutter, "footsteps upstairs", "who closed my locker", "is the hatch jammed"), naming the room. A bare "was that you?" is about the latest one, and the answer depends on whether it was her: an apology for load balancing, or a flat "No". With nothing on her board she says so, or treats it as the creature.
  - The rover topic adds readiness and the most worn subsystem.

`MarsAriaProbe` (console) runs a scripted chat of about 95 casual lines through the core and logs the transcript, for checking quality after edits. It ends with one morale line per trigger.

## Morale support

`UAriaSubsystem::TickMorale` checks the crew member every 5 s and, when something is weighing on them, A.R.I.A. speaks up with a line from the Earth archive (`FAriaDialogueCore::MoraleLine`): a lead tied to the live numbers, a short historical parallel, and a practical next step.

| Trigger | When |
|---|---|
| `breach` | An unsealed hull breach |
| `air` | SpO2 below 90 %, suit O2 below 25 %, or CO2 above 5,000 ppm |
| `fear` | Stress (biometric panic) at 50 % or more, heart rate above 118, or claustrophobic dread at 55 % or more |
| `tired` | Fatigue at 70 % or more |
| `sick` | Disease stage 2 or worse, or badly late on medication |
| `lonely` | 20 minutes without a word at the terminal (from Sol 2) |

Rules that keep it from nagging: nothing in the first minutes of a session or during suit training; at most one line per 7 minutes on Normal chatter and per 5 on Verbose, never on Minimal; never within 40 s of another A.R.I.A. line, while the terminal is open, or while A.R.I.A. or an audio log is speaking; the same mild trigger is not repeated twice in a row. The line is also added to the terminal history, so "tell me more" or "why?" continues it. Online, the last morale line goes into `<live_state>`, so the online mode knows what was said over the speakers.

The online system prompt has a matching **Earth archive** paragraph: the same events as the offline archive, permission to draw one short parallel when the crew member is frightened, worn out or alone, and a strict rule to keep names, dates and numbers accurate, paraphrase instead of quoting, and leave out anything uncertain.

## Station reports

1. `UAriaSubsystem` gathers physical telemetry: station modules, environment, crew sensors and the suit.
2. It reports on events: hull breach, decompression, gunfire bursts and critical vitals. These are rate-limited by `EventCooldownSeconds` (25 s). It also sends routine status as the chatter setting allows.
3. Offline, `BuildOfflineReport()` turns telemetry into at most three short, plain-English findings. Online, the telemetry goes to the API with the report persona.

Hallucination intensity is **never** included in anything A.R.I.A. sees, so it cannot "see" what the player sees. This is central to the horror.

## Keys and privacy

- The API key is read from the environment only. It is never a `UPROPERTY`, so it is never saved into assets, saves or config. Don't commit keys.
- A key in a client build can be extracted. For a public online release, route requests through your own backend.
- Release builds sent to players make no network calls unless the player sets the variable themselves.

Search `Saved/Logs/MarsSurvival.log` for `A.R.I.A.` to debug, for example `A.R.I.A. voice: 9.0 s of speech`.

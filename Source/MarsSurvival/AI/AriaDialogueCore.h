#pragma once

#include "CoreMinimal.h"

/** Something the base did recently (UMarsDirector), so A.R.I.A. can answer "was that you?" about the right thing. */
struct FAriaDisturbanceMemo
{
	enum EKind : uint8 { Reroute, Stutter, Sounds, Shift, Jam }; // same order as UMarsDirector::EDisturb
	EKind Kind = Reroute;
	FString Room;              // spoken: "the Med-Bay"
	FString Detail;            // "footsteps above", "ice core sample"...
	bool bUnexplained = false; // a reroute she did not order
	float Ago = 0.0f;          // seconds
};

/** Snapshot of everything A.R.I.A. can talk about, gathered by UAriaSubsystem at the moment of a reply. */
struct FAriaDialogueContext
{
	FString Objective;
	FString Location;
	FString Clock;
	int32 Sol = 1;
	bool bNight = false;
	float OutsideC = -60.0f;
	bool bDustStorm = false;
	bool bSolarStorm = false;
	bool bInTutorial = false;
	bool bFreeRoam = false;

	bool bHasVitals = false;
	float HeartRate = 75.0f;
	float SpO2 = 97.0f;
	float MetHb = 1.0f;
	float DoseMsv = 14.0f;
	float BioLoad = 0.0f;
	float Hydration = 0.7f;
	float Nutrition = 0.6f;
	float Fatigue = 0.1f;
	float HoursSinceMeds = 0.0f;
	float Neglect = 0.0f;
	int32 Stage = 0;

	float Stress = 0.0f;          // biometric panic level 0..1
	float HelmetCo2Ppm = 600.0f;

	bool bSuitOn = false;
	float SuitO2 = 1.0f;
	int32 Breaches = 0;
	int32 RecentShots = 0;
	float StationPower = 1.0f;

	bool bHasRover = false;
	bool bInRover = false;
	bool bRoverDocked = true;
	float RoverBattery = 1.0f;
	int32 RoverSamples = 0;

	bool bSleepAllowed = false;
	bool bDirectorateKnown = false;
	bool bTruthKnown = false;
	int32 LogsFound = 0;
	// Upper deck (Floor 2) and its roof instruments.
	bool bOnUpperDeck = false;
	bool bWeatherMastOk = true;
	bool bRelayOk = true;
	bool bTrackerOk = true;

	// Expeditions and the base acting up: wrecks, radiation, tight spaces, rover upkeep, disturbances.
	bool bInWreck = false;
	FString WreckName;                 // "KESTREL"
	FString WreckSection;              // "CABLE TRUNK"
	bool bWreckObjectiveTaken = false;
	float WreckObjectiveDistM = -1.0f; // how far the thing we came for is (-1 unknown)
	float DoseRate = 0.0f;             // mSv/h right now
	float SuitShield = 1.0f;           // radiation shield layer, 1 = fresh
	float Claustrophobia = 0.0f;       // 0..1 dread in a tight space
	float RoverReadiness = 1.0f;
	FString RoverWorstSystem;          // the most worn subsystem ("left track")
	float RoverWorstCondition = 1.0f;  // its condition, 1 = new
	float BaseTension = 0.0f;
	TArray<FAriaDisturbanceMemo> Disturbances; // newest first, the last five minutes only

	int32 Humour = 65;
	int32 Honesty = 90;
};

/**
 * A.R.I.A.'s local conversation core: the version of A.R.I.A. that runs with no uplink.
 *
 * It is not a language model, but it is built to feel like talking to someone:
 *  - forgiving input: casual typing, slang and typos are normalised ("ur", "im", "wats", "idk"...)
 *  - scored intents (about 60 topics) instead of first-keyword-wins
 *  - conversation memory: follow-ups ("why?", "tell me more", "and you?", "yes" / "no" to its own
 *    questions), the player's name, mood and likes, how long since they last talked
 *  - feelings: fear, sadness, loneliness, anger, boredom... answered as a friend would
 *  - many phrasings per topic, never the same one twice in a row, contractions throughout
 *  - unknown input gets a reflective, human answer instead of a list of commands
 *  - live data (vitals, objective, station, rover, story progress) woven into the answers
 *  - the Earth archive: real spaceflight and exploration history (Gagarin to Mars-500, Shackleton),
 *    told on request and drawn on as a parallel when the crew member is frightened, worn out or alone
 */
class MARSSURVIVAL_API FAriaDialogueCore
{
public:
	FAriaDialogueCore();

	/** A.R.I.A.'s reply to what the crew member typed. */
	FString Reply(const FString& PlayerText, const FAriaDialogueContext& Context, double Now);

	/**
	 * Unprompted morale support from the Earth archive. Trigger: "fear", "tired", "lonely", "sick",
	 * "breach" or "air". The archive becomes the conversation topic, so "tell me more" continues it.
	 */
	FString MoraleLine(const FString& Trigger, const FAriaDialogueContext& Context);

	/** How warm things are between you (flirting and kindness raise it, insults lower it): 0 .. 10. */
	int32 GetRapport() const { return Rapport; }

private:
	/** Playful, warm banter when the crew member flirts: witty, affectionate, never explicit, safety first. */
	FString AnswerFlirt(const FString& T, const FAriaDialogueContext& C);

	/** A one- or two-sentence historical parallel for a mood, or empty when none fits. */
	FString HistoryParallel(const FString& Mood);
	/** The next archive story not yet told in this conversation (starts over once all have been told). */
	FString NextHistory();
	/** Tell archive story Index and continue after it next time. */
	FString TellHistory(int32 Index);
	/** Weave a parallel into a feelings reply (every other time, before any closing question). */
	FString WithParallel(const FString& ReplyText, const FString& Mood);

	FString Route(const FString& T, const FString& Raw, const FAriaDialogueContext& C);
	FString Pick(const FString& Key, const TArray<FString>& Options);
	/** Facts that build on each other: first one first, then onwards ("tell me more" shares the cursor). */
	FString PickInOrder(const FString& Key, const TArray<FString>& Options);
	FString Name() const;
	FString Quip(const FAriaDialogueContext& C, const TArray<FString>& Options);

	FString AnswerFollowUp(const FString& T, const FAriaDialogueContext& C, bool& bHandled);
	FString AnswerFeeling(const FString& Feeling, const FAriaDialogueContext& C);
	FString AnswerIntent(int32 Intent, const FString& T, const FString& Raw, const FAriaDialogueContext& C);
	FString AnswerUnknown(const FString& T, const FString& Raw, const FAriaDialogueContext& C);

	FString StatusLine(const FAriaDialogueContext& C) const;
	FString ObjectiveLine(const FAriaDialogueContext& C);

	int32 LastIntent = -1;
	FString Expecting;        // what a short answer ("yes", "no", the riddle answer) refers to
	FString RiddleAnswer;
	FString RiddleShown;
	int32 MoreIndex = 0;
	FString Nickname;
	FString PlayerMood;
	TArray<FString> PlayerLikes;
	FString LastPlayerText;
	int32 Turns = 0;
	double LastTalk = -1000.0;
	TMap<FString, int32> Cursor;
	TSet<int32> HistoryTold;
	int32 HistoryCursor = 0;
	int32 Rapport = 0;
	FRandomStream Rng;
};

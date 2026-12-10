#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MarsNarrativeDirector.generated.h"

/** The four acts of the 12-Sol campaign, then the open-ended survival sandbox. */
UENUM()
enum class EMarsChapter : uint8
{
	Isolation,      // Sols 1-3: routine, rover calibration, seismic network, corrupted Ares-III telemetry
	Contamination,  // Sols 4-7: exposure, failing equipment, Earth vs A.R.I.A., deep-crater expeditions
	Collapse,       // Sols 8-11: solar storms, acute symptoms, the RTG choice, the truth about the quarantine
	Climax,         // Sol 12: the uplink under siege
	FreeRoam        // after the finale: keep surviving, exploring and upgrading indefinitely
};

/** One linear story objective. Completed by a reported event or by a polled world condition. */
struct FMarsStoryStep
{
	EMarsChapter Chapter = EMarsChapter::Isolation;
	int32 Sol = 1;                                 // the Sol this beat belongs to (HUD / pause menu)
	FString Text;
	FName Event;                                   // completes when Report(Event) arrives
	TFunction<bool(UWorld*)> Poll;                 // ...or when this returns true
	UClass* TargetClass = nullptr;                 // wayfinding target: nearest actor of this class
	FName TargetTag;                               // ...optionally with this actor tag
	FString AriaOnComplete;                        // A.R.I.A. line when the step completes
	TFunction<void(UWorld*)> OnStart;              // e.g. trigger a dust squall, a storm, an encounter
	bool bAcceptPriorEvent = true;                 // already-fired events complete it instantly (no soft-locks)
	bool bDowntime = false;                        // free-time step: shows the optional Sol routine checklist
	bool bSleep = false;                           // "end of the Sol" step: the bunk is unlocked
	bool bAddedV2 = false;                         // inserted in story version 2 (wreck missions): old saves map around it
};

/** One optional crew-routine activity (Sol 1 free time). */
struct FMarsRoutineItem
{
	FString Label;
	bool bDone = false;
};

/** An audio log being played back (timed subtitles + voice). */
struct FMarsAudioLogPlayback
{
	bool bActive = false;
	FString Title;
	FString Speaker;
	TArray<FString> Lines;
	int32 Line = -1;
	float LineTime = 0.0f;
	float LineDuration = 0.0f;
	float Pitch = 118.0f;
};

/**
 * Story / progression director for the 12-Sol campaign (roughly 35-45 real minutes per Sol at the
 * 1 : 24 clock). Tracks the current objective, act and Sol; drives symptom escalation (NarrativeEscalation),
 * weather, scripted storms / squalls / encounters; provides the wayfinding target for the HUD, floor
 * chevrons and light pillars; plays recovered audio logs; and opens the free-roam sandbox after the finale.
 * Gameplay code reports beats with UMarsNarrativeDirector::Report(this, TEXT("Event")); every interaction
 * reports "Used_<StationClass>" and every consumed item "Took_<ItemType>" automatically.
 */
UCLASS()
class MARSSURVIVAL_API UMarsNarrativeDirector : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMarsNarrativeDirector* Get(const UObject* WorldContext);
	static void Report(const UObject* WorldContext, FName Event);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UMarsNarrativeDirector, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return bStarted; }

	void StartStory();
	bool IsStarted() const { return bStarted; }

	int32 GetStepIndex() const { return StepIndex; }
	void SetStepIndex(int32 Index); // save / load

	/** Layout version of the step list (2: the KESTREL / MERIDIAN wreck missions were inserted). */
	static constexpr int32 StoryVersion = 2;
	/** A step index saved by an older build -> the same beat in the current list (inserted steps are skipped). */
	int32 MigrateLegacyStep(int32 LegacyIndex) const;
	int32 GetStepCount() const { return Steps.Num(); }

	EMarsChapter GetChapter() const;
	FString GetChapterTitle() const;
	FString GetObjectiveText() const;
	/** Sol the current beat belongs to. */
	int32 GetStorySol() const;
	AActor* GetObjectiveTarget() const { return CachedTarget.Get(); }
	float GetEscalation() const { return Escalation; }
	float GetObjectiveFlash() const { return ObjectiveFlash; }

	/** Surface EVA is only authorised once the story reaches the rover. */
	bool IsEvaAuthorized() const;
	FString GetEvaLockReason() const;

	/** The bunk only lets you sleep through the night once the Sol's work is done (or in free roam). */
	bool IsSleepAllowed() const;
	bool IsCurrentStepSleep() const { return Steps.IsValidIndex(StepIndex) && Steps[StepIndex].bSleep; }

	/** Events seen so far (persisted). */
	const TSet<FName>& GetFiredEvents() const { return FiredEvents; }
	void SetFiredEvents(const TArray<FName>& Events) { FiredEvents = TSet<FName>(Events); }
	bool HasFired(FName Event) const { return FiredEvents.Contains(Event); }

	/** Temporary dust squall forced by a story beat (seconds). */
	void StartSquall(float Seconds) { SquallRemaining = Seconds; }

	/** Free-time step with the optional Sol routine (exercise, hydroponics, rec console, mail). */
	bool IsDowntimeStep() const { return Steps.IsValidIndex(StepIndex) && Steps[StepIndex].bDowntime; }
	TArray<FMarsRoutineItem> GetRoutine() const;
	int32 GetRoutineDoneCount() const;

	bool AreWaypointsEnabled() const { return bWaypoints; }
	void ToggleWaypoints() { bWaypoints = !bWaypoints; }

	/** Data logs recovered so far (title + text), for the pause menu archive. */
	const TArray<FString>& GetLogTitles() const { return LogTitles; }
	void AddLog(const FString& Title) { LogTitles.AddUnique(Title); }
	void SetLogs(const TArray<FString>& Titles) { LogTitles = Titles; }

	// ---- Audio logs ----
	void PlayAudioLog(const FString& Title, const FString& Speaker, const TArray<FString>& Lines, float PitchHz, FName Event);
	const FMarsAudioLogPlayback& GetAudioLog() const { return AudioLog; }

	// ---- The Sol 9 choice ----
	bool ChoseDecryption() const { return HasFired(TEXT("Choice_Decrypt")); }

	// ---- Free roam ----
	bool IsFreeRoam() const { return bFreeRoam; }
	void StartFreeRoam();
	FString GetFreeRoamOrder() const;

	/**
	 * The pause-menu mission log, one line per entry: objectives done so far grouped by Sol (routine and sleep beats
	 * left out), the current one, the expedition record (rover, wreck sites, samples) and what was recovered
	 * (data / audio logs, personal items). Header lines start with "#".
	 */
	TArray<FString> GetMissionLog() const;

	/** A.R.I.A.'s story lines for every beat completed so far (rebuilt from progress, so it survives save/load). */
	TArray<FString> GetStoryLinesSoFar() const;

	/** The player has read the decrypted Directorate file (Sol 10). */
	bool IsTruthRevealed() const;

	/** The horror director asks for a scripted manifestation (consumed when read). */
	bool ConsumeForcedEncounter() { const bool b = bForcedEncounter; bForcedEncounter = false; return b; }
	void ForceEncounter() { bForcedEncounter = true; }

private:
	void BuildSteps();
	void Advance();
	void RefreshTarget();
	void EnterStep();
	void TickAudioLog(float DeltaTime);
	void TickFreeRoam(float DeltaTime);
	AActor* FindTagged(FName Tag) const;

	TArray<FMarsStoryStep> Steps;
	int32 StepIndex = 0;
	bool bStarted = false;
	bool bWaypoints = true;
	bool bFreeRoam = false;
	bool bForcedEncounter = false;
	float Escalation = 0.0f;
	float ObjectiveFlash = 0.0f;
	float TargetRefresh = 0.0f;
	TWeakObjectPtr<AActor> CachedTarget;
	TArray<FString> LogTitles;
	TSet<FName> FiredEvents;
	int32 EvaStepIndex = INDEX_NONE;
	float SquallRemaining = 0.0f;
	bool bSquallActive = false;
	FMarsAudioLogPlayback AudioLog;
	float RestoreVoicePitch = 88.0f;
	int32 FreeRoamOrder = 0;
	float FreeRoamTimer = 0.0f;
	mutable TMap<FName, TWeakObjectPtr<AActor>> TagCache;
};

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MarsRadiationSystem.generated.h"

class AMarsCharacter;

/** How hot the crew member's current spot is (drives the HUD readout and A.R.I.A.'s warnings). */
UENUM()
enum class EMarsRadLevel : uint8
{
	Background,   // < 0.5 mSv/h
	Elevated,     // 0.5 - 3
	High,         // 3 - 10
	Severe        // > 10: minutes count
};

/** One point source of ionising radiation: a cracked RTG, a reactor core, activated wreckage. */
struct FMarsRadSource
{
	TWeakObjectPtr<AActor> Owner;
	FVector Location = FVector::ZeroVector;
	/** Dose rate one metre from the source (mSv/h, before shielding). */
	float PeakMsvPerHour = 10.0f;
	/** Beyond this the source fades into the background. */
	float RadiusCm = 2000.0f;
	float Scale = 1.0f;
	FString Label;
};

/**
 * Point-source radiation for wrecks and reactor debris, on top of the planet's background (which the biometrics
 * component already integrates).
 *
 *  - Inverse-square falloff from each source, tapered to nothing at its radius. Bulkheads between you and the
 *    source cut the dose (one line trace per source), so the geometry of a wreck is the shielding puzzle.
 *  - Shielding: the rover cab (worse with hull damage) and the suit's hydrogen-rich shield layer, which saturates
 *    under exposure (SHIELD %); a strained shield lets more through, glitches the suit electronics, and at the end
 *    embrittles the seals. The EVA rack resets it.
 *  - Exposure stress: a smoothed measure the hallucination director reads - radiation makes the symptoms louder.
 *  - A.R.I.A. calls out each step up in level, and when you get clear.
 * The dose reaches the body through AMarsCharacter::AddHazardDoseRate (same path as surface hotspots).
 */
UCLASS()
class MARSSURVIVAL_API UMarsRadiationSystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMarsRadiationSystem* Get(const UObject* WorldContext);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UMarsRadiationSystem, STATGROUP_Tickables); }
	virtual void Deinitialize() override;

	void AddSource(AActor* Owner, const FVector& Location, float PeakMsvPerHour, float RadiusCm, const FString& Label);
	void RemoveSourcesOf(const AActor* Owner);
	/** Multiplies every source of Owner (e.g. a breached core spikes after it is disturbed). */
	void SetSourceScale(const AActor* Owner, float Scale);

	/** Unshielded rate from all sources at a point (line-of-sight bulkhead shielding included). */
	float GetRateAt(const FVector& Location, const AActor* IgnoreActor = nullptr) const;

	/** What the crew member is receiving from these sources right now, after cab / suit shielding (mSv/h). */
	float GetPlayerRate() const { return PlayerRate; }
	EMarsRadLevel GetLevel() const { return Level; }
	static FString LevelName(EMarsRadLevel InLevel);
	/** 0..1 smoothed exposure: radiation feeds the hallucinations. */
	float GetStress01() const { return Stress; }
	/** Nearest strong source within its radius (empty if none). */
	FString GetNearestLabel() const { return NearestLabel; }
	/** Dev / test: count of registered sources. */
	int32 GetSourceCount() const { return Sources.Num(); }

private:
	AMarsCharacter* FindPlayer() const;
	void Announce(EMarsRadLevel NewLevel, EMarsRadLevel OldLevel);

	TArray<FMarsRadSource> Sources;
	TWeakObjectPtr<AMarsCharacter> AppliedTo;
	float AppliedRate = 0.0f;
	float PlayerRate = 0.0f;
	float Stress = 0.0f;
	float Accum = 0.0f;
	float AriaCooldown = 0.0f;
	float PeakSinceClear = 0.0f;
	EMarsRadLevel Level = EMarsRadLevel::Background;
	FString NearestLabel;
};

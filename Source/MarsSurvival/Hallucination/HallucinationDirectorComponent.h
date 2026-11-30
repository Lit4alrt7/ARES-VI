#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Player/PlayerBiometricsComponent.h"
#include "HallucinationDirectorComponent.generated.h"

class AMarsPhantomActor;

/**
 * Turns the biometric hallucination cascade into perception:
 *  - Stage 2: auditory pareidolia (footsteps in empty corridors, metal scraping behind bulkheads, knocks)
 *  - Stage 3+: collision-less shadow figures darting at the edge of vision (bullets pass through them)
 *  - Vavilov-Cherenkov flashes -> retro post-process + audio zap
 *  - REAL structural groans when seals cold-contract, so the player can never be sure what is real
 * All audio is procedural (UMarsAudioManager). Optional captions for accessibility.
 */
UCLASS(ClassGroup = (MarsSurvival), meta = (BlueprintSpawnableComponent))
class MARSSURVIVAL_API UHallucinationDirectorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHallucinationDirectorComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintPure, Category = "Hallucination")
	bool HasRecentPhantom(float WithinSeconds) const;

	/** What the crew member thinks they perceived, in their own words. */
	UFUNCTION(BlueprintPure, Category = "Hallucination")
	FString GetLastPhantomDescription() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hallucination")
	TSubclassOf<AMarsPhantomActor> PhantomClass;

	/** Captions such as "[footsteps behind you]" (accessibility). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hallucination")
	bool bShowCaptions = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hallucination")
	float GroanChancePerSecond = 0.06f;

	/** 0..1 combined pressure: neglected illness, story escalation, radiation stress, base tension, panic, a wreck around you. */
	float GetThreat() const { return LastThreat; }

	/** Dev / tests: force one manifestation of a given kind now (see EManifest order). Returns false if it could not be placed. */
	bool DevManifest(int32 Kind);

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandlePhantom(EPhantomType Type, float Intensity);

	UFUNCTION()
	void HandleCherenkovFlash(float Strength);

private:
	void SpawnVisualPhantom(EPhantomType Type, float Intensity);
	void PlayAudioPhantom(EPhantomType Type, float Intensity);
	void UpdateStructuralGroans(float DeltaTime);
	void UpdatePeekers(float DeltaTime);
	void UpdateHorrorAmbience(float DeltaTime);

	/**
	 * Guaranteed encounters: Threat = max(neglect of treatment / sleep / O2, story escalation). Above 0.3 the
	 * creature manifests on a cooldown that shrinks from ~150 s to ~40 s: crawling out of a ceiling vent,
	 * stalking from behind (it moves while you are not looking, then lunges and strikes), or standing in the
	 * rover's path. Story beats can force one immediately. Every placement has a fallback, so it always comes.
	 */
	void UpdateEncounters(float DeltaTime);
	bool SpawnVentCrawler(float Threat);
	void SpawnStalker(float Threat);
	void SpawnRoadGhost(class AMarsTrackedRover* Rover);
	float EncounterTimer = 60.0f;
	float RaspTimer = 90.0f;
	float DroneTimer = 60.0f;
	float GhostDoorTimer = 50.0f;
	bool FindPeekSpot(FVector& OutLocation, FVector& OutLean) const;
	float PeekTimer = 30.0f;
	bool FindPhantomLocation(EPhantomType Type, FVector& OutLocation) const;
	void Caption(const TCHAR* Text);

	EPhantomType LastPhantomType = EPhantomType::Footsteps;
	double LastPhantomTime = -1000.0;

	// ---- "Anywhere and nowhere": a context-aware bag of manifestations that never repeats the last two ----
	enum class EManifest : uint8 { VentCrawler, Stalker, CornerPeek, CctvIntrusion, RoadGhost, RoverWatcher, WreckLurker, BulkheadKnocks, Count };
	float ComputeThreat(bool& bOutInWreck) const;
	bool TryManifest(EManifest Kind, float Threat);
	bool SpawnWreckLurker(float Threat);
	bool SpawnCctvIntrusion(float Threat);
	bool SpawnRoverWatcher(float Threat);
	bool SpawnCornerPeek(float Threat);
	bool StartBulkheadKnocks();
	void UpdateKnocks(float DeltaTime);
	TArray<uint8> RecentManifest;
	float LastThreat = 0.0f;
	float GlimpseTimer = 150.0f;
	float FollowUp = -1.0f;
	int32 KnocksLeft = 0;
	float KnockTimer = 0.0f;
	FVector KnockPos = FVector::ZeroVector;
	FVector KnockStep = FVector::ZeroVector;
};

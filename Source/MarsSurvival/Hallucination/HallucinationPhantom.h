#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HallucinationPhantom.generated.h"

class UStaticMeshComponent;

/**
 * A cognitive phantom: the crew member's brain projecting an uncanny biological shadow creature
 * (Stage 2+). Built procedurally (hunched torso, elongated swaying arms, digitigrade legs, glowing eyes).
 *
 * Behaviour: stalks -> freezes and stares back when looked at -> lunges with a shriek -> vanishes.
 * It has NO collision. A bullet that crosses its silhouette triggers the "ballistic awakening":
 * the gunshot shocks the nervous system, the creature collapses and dissolves into black ash/static
 * in under 1.5 s, clarity returns briefly - and the round continues into the bulkhead behind it.
 */
UCLASS(Blueprintable)
class MARSSURVIVAL_API AHallucinationPhantom : public AActor
{
	GENERATED_BODY()

public:
	AHallucinationPhantom();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "Phantom")
	void InitPhantom(APawn* InViewer, float InIntensity);

	/** True if the segment passes through the creature's silhouette (capsule test, no physics). */
	bool TestSegment(const FVector& Start, const FVector& End) const;

	/** The bullet awakening: collapse, dissolve to ash, restore clarity. */
	UFUNCTION(BlueprintCallable, Category = "Phantom")
	void Awaken();

	/** Corner / doorway peeker: half-hidden behind a jamb, vanishes the moment it is looked at or lit. */
	void InitPeeker(APawn* InViewer, float InIntensity, const FVector& LeanDirection);

	/** Exists only for security cameras (bVisibleInSceneCaptureOnly): stands still and stares at the lens. */
	void InitFeedGhost(const FVector& LensLocation, float Seconds);

	/** Crawls out of a ceiling vent upside down, down the wall, then stalks the crew member. */
	void InitVentCrawler(APawn* InViewer, float InIntensity, const FVector& CeilingPoint, const FVector& FloorPoint);

	/** A stalker that only moves while you are not looking - and lunges when it reaches you. */
	void InitStalker(APawn* InViewer, float InIntensity);

	/**
	 * Vent ambush: hunched in a maintenance shaft (scaled to fit a 1.35 m duct), eyes on you, daring you to shoot.
	 * Look away and it is closer; wait and it lunges. Its strike is psychosomatic; a round through it dissolves it.
	 */
	void InitVentAmbush(APawn* InViewer, float InIntensity);

	/** Standing in the rover's path in the dark; gone when the headlights reach it. */
	void InitRoadGhost(APawn* InViewer, float Seconds);

	UFUNCTION(BlueprintPure, Category = "Phantom")
	bool IsDissolving() const { return State == EState::Collapsing; }

	bool IsFeedGhost() const { return State == EState::FeedGhost; }

	/** About to strike (staring you down or lunging), or creeping up within RangeCm. Peekers and feed ghosts never count. */
	bool IsMenacing(const FVector& ViewerLocation, float RangeCm) const
	{
		if (State == EState::Staring || State == EState::Lunging)
		{
			return true;
		}
		return (State == EState::Stalking || State == EState::Crawling) && FVector::Dist(GetActorLocation(), ViewerLocation) < RangeCm;
	}

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Phantom")
	float StalkSpeed = 70.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Phantom")
	float LungeSpeed = 950.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Phantom")
	float StareBeforeLungeSeconds = 2.4f;

private:
	enum class EState : uint8 { Stalking, Staring, Lunging, Vanishing, Collapsing, Peeking, Scuttling, FeedGhost, Crawling, RoadGhost };

	void BuildCreature();
	void SpawnAsh();
	void SetGlow(float Eyes, float Body);
	bool IsViewerLookingAtMe(float& OutDistance) const;

	UPROPERTY(Transient) TObjectPtr<USceneComponent> BodyPivot;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HeadPivot;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ArmL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ArmR;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> EyeParts;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> BodyParts;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> AshParts;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> TwitchParts;
	TArray<FRotator> TwitchBase;
	FVector FeedLens = FVector::ZeroVector;
	TArray<FVector> AshVelocity;

	TWeakObjectPtr<APawn> Viewer;
	EState State = EState::Stalking;
	float StateTime = 0.0f;
	float Age = 0.0f;
	float Lifetime = 10.0f;
	float Intensity = 0.6f;
	FVector LeanDir = FVector::ZeroVector;
	FVector PeekBase = FVector::ZeroVector;
	bool IsViewerLookingDirectly(float CosAngle) const;
	FVector StalkDir = FVector::ForwardVector;
	FVector CrawlFrom = FVector::ZeroVector;
	FVector CrawlTo = FVector::ZeroVector;
	float UnwatchedTime = 0.0f;
	bool bStalker = false;
	bool bAshSpawned = false;
	void Strike();
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MarsInteractable.h"
#include "MarsWreck.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class AMarsCharacter;
class AMarsWreck;

UENUM(BlueprintType)
enum class EMarsWreckKind : uint8
{
	/** Directorate surveillance platform SV-7 KESTREL: the "dead" relay that forged Earth's orders (Sol 6). */
	Kestrel,
	/** Ares-III supply ship MERIDIAN: came down on landing; crew deck, cargo hold and a cracked reactor (Sol 10). */
	Meridian,
	/** Orbital tanker TETHYS: broke in two on entry; medical cache beside a leaking isotope tank (optional). */
	Tethys
};

/** A fixed crash site. Shared by the terrain generator (it flattens a pad here) and the surface generator. */
struct FMarsWreckSite
{
	EMarsWreckKind Kind = EMarsWreckKind::Kestrel;
	FVector2D Location = FVector2D::ZeroVector;
	/** Yaw of the wreck's +X (the breach faces -X). */
	float Yaw = 0.0f;
	float PadRadius = 3600.0f;
};

/** One section of a wreck interior: pure layout data, rebuilt deterministically wherever it is needed. */
struct FMarsWreckSection
{
	enum class EType : uint8 { Breach, Corridor, Room, Crawl, Core, DeadEnd, Exit, Hold, Crew };

	struct FDoor
	{
		uint8 Wall = 1;          // 1 front (+X), 2 left (-Y), 3 right (+Y)
		float Offset = 0.0f;     // along the wall (front: Y; sides: X)
		float W = 120.0f;
		float H = 210.0f;
		bool bOutside = false;   // a hole to the surface (no section behind it)
	};

	EType Type = EType::Corridor;
	FString Name;
	/** Un-rolled frame: entry centre on the floor (outer face of the back wall) -> wreck space. +X runs along the section. */
	FTransform Frame = FTransform::Identity;
	/** Interior length (back wall X 0..T, interior T..L, front wall L..L+T), width and height. */
	float L = 400.0f, W = 240.0f, H = 260.0f;
	/** The section sags about its own axis (degrees). */
	float Roll = 0.0f;
	/** Entry hole in the back wall (size of the door that leads here). */
	float EntryW = 120.0f, EntryH = 210.0f;
	TArray<FDoor> Doors;
	/** 0 none, 1 steady emergency, 2 flicker, 3 strobe, 4 dying. */
	uint8 LightMode = 1;
	FLinearColor LightColor = FLinearColor(1.0f, 0.12f, 0.04f);
	/** 0..1 how tight it feels (crawl trunks 1). */
	float Cramped = 0.4f;

	FTransform GeoFrame() const { return FTransform(FRotator(0.0f, 0.0f, Roll)) * Frame; }
	FTransform DoorFrame(int32 DoorIndex) const;
	bool Contains(const FVector& WreckLocal, float Margin) const;
};

/**
 * A large crashed spacecraft, built procedurally like the station: a chain of hull sections (breach, corridors,
 * holds, crew decks, crawl trunks, dead ends and a hot core room), twisted metal, missing panels, hanging cable,
 * flickering emergency lights, and what is left of the people who flew her. Everything is collision-true.
 *
 * Gameplay:
 *  - Radiation sources (registered with UMarsRadiationSystem) around the core and on activated debris outside.
 *  - Taking the core objective (AMarsWreckObjective) triggers a power surge: the lights die and come back on
 *    emergency strobes, the core spikes, the corridor you came in by collapses (only once you are clear of it),
 *    and the creature wakes. The way out is the crawl trunk behind the core to a hull rupture - there is always
 *    a second exit, so the collapse can never trap you.
 *  - Entering reports Entered_<KIND>; the objective Wreck_<KIND>; leaving afterwards Escaped_<KIND>.
 *  - Haunt points (alcoves, the dark beyond bulkheads) for the hallucination director while you are inside.
 */
UCLASS(Blueprintable)
class MARSSURVIVAL_API AMarsWreck : public AActor
{
	GENERATED_BODY()

public:
	AMarsWreck();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wreck")
	EMarsWreckKind Kind = EMarsWreckKind::Kestrel;

	static const TArray<FMarsWreckSite>& GetSites();
	/** Centre of the wreck's footprint in its own space (the site location is this point). */
	static FVector2D GetLayoutCenter(EMarsWreckKind InKind);
	static FString KindName(EMarsWreckKind InKind);
	static FName KindTag(EMarsWreckKind InKind);
	static FName ObjectiveEvent(EMarsWreckKind InKind);
	static FName EntryEvent(EMarsWreckKind InKind);
	static FName EscapeEvent(EMarsWreckKind InKind);
	static AMarsWreck* FindWreckAt(const UObject* WorldContext, const FVector& WorldLocation, float Margin = 0.0f);
	static AMarsWreck* FindWreck(const UObject* WorldContext, EMarsWreckKind InKind);

	bool IsInside(const FVector& WorldLocation, float Margin = 0.0f) const;
	/** 0..1 how cramped the section at this point is. */
	float GetCrampedness(const FVector& WorldLocation) const;
	FString GetSectionName(const FVector& WorldLocation) const;
	/** Alcoves and shadows the creature uses while you are inside (world). */
	void GetHauntPoints(TArray<FVector>& Out) const;
	/** Outside the breach, on the ground (world). */
	FVector GetEntryPoint() const;
	/** Standing in front of the objective (world). */
	FVector GetObjectivePoint() const;
	/** Outside the escape rupture, on the ground (world). */
	FVector GetExitPoint() const;
	FString GetDisplayName() const;

	bool IsObjectiveTaken() const { return bObjectiveTaken; }
	bool IsCollapsed() const { return bCollapsed; }
	void OnObjectiveTaken(AMarsCharacter* By);

	/** Dev: teleport points by name ("entry", "core", "exit", "inside"). */
	bool GetDevPoint(const FString& Which, FVector& OutLocation, float& OutYaw) const;

private:
	void BuildLayout(TArray<FMarsWreckSection>& Out) const;
	void BuildSection(USceneComponent* Pivot, const FMarsWreckSection& S, int32 Index, FRandomStream& Rng);
	void BuildExterior(USceneComponent* Root, FRandomStream& Rng);
	void AddRemains(USceneComponent* Parent, const FVector& Location, float Yaw, int32 Pose, const FLinearColor& SuitColor);
	void AddDebrisPile(USceneComponent* Parent, const FVector& Center, const FVector& Extent, FRandomStream& Rng, bool bCollision, FName Tag);
	void AddEmergencyLight(USceneComponent* Parent, const FVector& Location, const FLinearColor& Color, uint8 Mode, float Radius, bool bShadows);
	void SetCollapsed(bool bNewCollapsed);
	void SpawnContents();
	void UpdateLights(float DeltaTime);
	void UpdatePlayer(float DeltaTime);
	FVector WreckToWorld(const FVector& Local) const { return GetActorTransform().TransformPosition(Local); }

	TArray<FMarsWreckSection> Sections;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> Lights;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> LampMIDs;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> CollapseParts;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedContents;

	TArray<bool> CollapseSolid;
	TArray<float> LightBase;
	TArray<uint8> LightMode;
	TArray<float> LightSeed;
	TArray<FLinearColor> LampColor;

	bool bObjectiveTaken = false;
	bool bCollapsed = false;
	bool bCollapsePending = false;
	bool bPlayerInside = false;
	bool bWasInsideEver = false;
	bool bBeaconKnown = false;
	float SurgeTime = 0.0f;
	float SpikeTime = 0.0f;
	float Time = 0.0f;
	float PlayerCheck = 0.0f;
	float CreakTimer = 8.0f;
	float DripTimer = 5.0f;
	FVector CollapseCenter = FVector::ZeroVector;
};

/**
 * The thing you came for: the KESTREL's cipher core, the MERIDIAN's waveguide and cryo-pump, the TETHYS medical
 * cache. Hold E to work it free (it takes a while, and the core is right there). Taking it pays out into the
 * inventory, reports the wreck's objective event and sets the wreck off (see AMarsWreck::OnObjectiveTaken).
 */
UCLASS()
class MARSSURVIVAL_API AMarsWreckObjective : public AActor, public IMarsInteractable
{
	GENERATED_BODY()

public:
	AMarsWreckObjective();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual void InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wreck")
	EMarsWreckKind Kind = EMarsWreckKind::Kestrel;

	UPROPERTY(Transient)
	TObjectPtr<AMarsWreck> Wreck;

	bool IsTaken() const { return bTaken; }
	void MarkTaken();

	static float HoldSeconds() { return 6.0f; }

private:
	FString ObjectiveName() const;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Payload;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> GlowParts;

	float Progress = 0.0f;
	double LastHold = -10.0;
	bool bTaken = false;
	float Time = 0.0f;
	float SparkTimer = 0.0f;
};

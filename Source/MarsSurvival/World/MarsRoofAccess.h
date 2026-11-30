#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MarsInteractable.h"
#include "MarsRoofAccess.generated.h"

class UStaticMeshComponent;

UENUM()
enum class EMarsRoofSensorRole : uint8
{
	/** Feeds the Observation Deck weather page. */
	WeatherMast,
	/** Carries the deep-space band for A.R.I.A.'s core receiver. */
	RelayPanel,
	/** Keeps the roof array pointed at the sun (station power margin). */
	SolarTracker
};

/**
 * Instrument on the roof catwalk. Dust storms and solar storms can knock it out (sparks, red lamp, a bent arm or a
 * sprung door); out on the roof in a suit, hold E to fix it. Never needed for the story - but a dead weather mast
 * blinds the Observation Deck and a dead relay deafens A.R.I.A.'s receiver until someone goes up there.
 */
UCLASS()
class MARSSURVIVAL_API AMarsRoofSensor : public AActor, public IMarsInteractable
{
	GENERATED_BODY()

public:
	AMarsRoofSensor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual void InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Roof")
	EMarsRoofSensorRole SensorRole = EMarsRoofSensorRole::WeatherMast;

	bool IsDamaged() const { return bDamaged; }
	void SetDamaged(bool bNewDamaged);

	/** True unless a sensor of this role exists and is damaged. */
	static bool IsWorking(const UObject* WorldContext, EMarsRoofSensorRole SensorRole);
	static FString RoleName(EMarsRoofSensorRole SensorRole);

private:
	void SetLamp(const FLinearColor& Color, float Emissive);

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Hurt;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Lamp;

	bool bDamaged = false;
	float RepairProgress = 0.0f;
	double LastHold = 0.0;
	float StormCheck = 40.0f;
	float SparkTimer = 0.0f;
};

/**
 * Roof access hatch. Inside (A.R.I.A.'s core): a ceiling hatch with a fixed ladder up to it. Outside: a raised
 * coaming on the roof catwalk. The pair works as a one-person lock: inside, you need your suit on (A.R.I.A. tells you
 * so, it never locks you out of anything else); outside, it always lets you back in. Cycling takes a couple of
 * seconds, then you climb through.
 */
UCLASS()
class MARSSURVIVAL_API AMarsRoofHatch : public AActor, public IMarsInteractable
{
	GENERATED_BODY()

public:
	AMarsRoofHatch();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	/** False: the ceiling hatch inside (origin on the floor under it). True: the coaming on the roof (origin on the roof). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Roof")
	bool bExterior = false;

	/** Inside: floor-to-ceiling height of the room. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Roof")
	float CeilingHeight = 340.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Roof")
	TObjectPtr<AMarsRoofHatch> Partner;

	/** Where someone coming through this hatch stands (world). */
	FVector GetExitPoint() const;

private:
	/** Catches the interaction trace across the ladder / hatch well (blocks nothing else). */
	UPROPERTY(VisibleAnywhere, Category = "Roof")
	TObjectPtr<class UBoxComponent> UseVolume;

	TWeakObjectPtr<AMarsCharacter> Cycling;
	float CycleTime = 0.0f;
};

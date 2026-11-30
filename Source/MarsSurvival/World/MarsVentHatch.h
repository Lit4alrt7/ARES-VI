#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MarsInteractable.h"
#include "MarsVentHatch.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class AMarsBaseModule;
class AMarsCharacter;
class AHallucinationPhantom;

UENUM()
enum class EMarsVentFault : uint8
{
	None,
	/** The actuator seized part-way: the grille is stuck, sparks at the motor. Manual release (hold E). */
	Jammed,
	/** The shaft fan stalled: the hatch holds itself open to ventilate the duct. Reset the breaker (hold E). */
	Airflow,
	/** Shot: the grille is bent and stuck where it is. Work it free (hold E). */
	Damaged
};

/**
 * Pressure-rated vent hatch at one end of a maintenance shaft: a lined sleeve through the wall, hazard-striped
 * bezels, a louvred grille that slides into the wall pocket, and a push-button panel on BOTH sides (one on the
 * room wall, one inside the shaft) so it opens and closes from either side. A safety sensor stops it closing on
 * you. A fan unit inside the shaft keeps the air moving.
 *
 * Breakdowns: the actuator jams (the first one is scripted, on the third use), the fan stalls, or a round bends the
 * grille. A.R.I.A. explains each the first time it happens (MarsHints) and the panel prompt says what to do.
 *
 * Something lives in the shaft: entering it after the first Sol can start a scripted phantom ambush (and later, at
 * random when the infection is bad). It is a hallucination - its strike is psychosomatic shock; shoot it and it
 * comes apart.
 */
UCLASS()
class MARSSURVIVAL_API AMarsVentHatch : public AActor, public IMarsInteractable
{
	GENERATED_BODY()

public:
	AMarsVentHatch();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual void InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	/** Break (or repair, with None) the hatch now. */
	void SetFault(EMarsVentFault NewFault);
	EMarsVentFault GetFault() const { return Fault; }
	bool IsOpen() const { return Open01 > 0.9f; }
	/** Start the phantom ambush in the shaft behind this hatch. */
	void StartAmbush();

	/** Opening in the walls (width, height), cm. */
	UPROPERTY(EditAnywhere, Category = "Vent")
	FVector2D Opening = FVector2D(110.0f, 120.0f);

	/** Distance from the actor to the shaft-side face of the wall (+X). */
	UPROPERTY(EditAnywhere, Category = "Vent")
	float InnerDepth = 10.0f;

	/** Distance from the actor to the room-side face (-X): the shaft's end wall plus the room wall it is set against. */
	UPROPERTY(EditAnywhere, Category = "Vent")
	float OuterDepth = 30.0f;

	UPROPERTY(EditAnywhere, Category = "Vent")
	float ShaftHalfWidth = 65.0f;

	UPROPERTY(EditAnywhere, Category = "Vent")
	float ShaftLength = 800.0f;

	UPROPERTY(EditAnywhere, Category = "Vent")
	TObjectPtr<AMarsBaseModule> Shaft;

	UPROPERTY(EditAnywhere, Category = "Vent")
	FString Label = TEXT("M-1");

	/** Whether the creature can ambush you in the space behind this hatch (off for short ladder chutes). */
	UPROPERTY(EditAnywhere, Category = "Vent")
	bool bAmbushes = true;

	/** Whether a fan unit is fitted on the shaft wall opposite the button panel (off in tight chutes). */
	UPROPERTY(EditAnywhere, Category = "Vent")
	bool bFan = true;

private:
	void Build();
	void BuildPanel(int32 Index, const FVector& Location, const FRotator& Rotation);
	void SetLamps(const FLinearColor& Color, float Emissive);
	AMarsCharacter* Player() const;
	bool IsPlayerInDoorway(const AMarsCharacter* C) const;
	void Toggle(AMarsCharacter* C);
	void OnPlayerEnteredShaft(AMarsCharacter* C);
	float FixSeconds(const AMarsCharacter* C) const;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Blocker;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Grille;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> FanRotor;

	/** [0] room side, [1] shaft side. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> ButtonCaps;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Lamps;

	TWeakObjectPtr<AHallucinationPhantom> Ambush;

	float Open01 = 0.0f;
	bool bWantOpen = false;
	EMarsVentFault Fault = EMarsVentFault::None;
	float StuckAt = 0.0f;
	float FixProgress = 0.0f;
	double LastHold = 0.0;
	float ButtonPress[2] = { 0.0f, 0.0f };
	float SparkTimer = 0.0f;
	float FanSpeed = 1.0f;
	float FanAngle = 0.0f;
	int32 Uses = 0;
	int32 Entries = 0;
	bool bPlayerInShaft = false;
	bool bFaultHintPending = false;
	float AmbushEndTimer = -1.0f;
	float AmbushCooldown = 0.0f;
	bool bWasMoving = false;
};

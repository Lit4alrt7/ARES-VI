#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MarsInteractable.h"
#include "MarsBulkheadDoor.generated.h"

class UStaticMeshComponent;
class AMarsBaseModule;

/**
 * Pressure bulkhead between two compartments: twin sliding leaves, frame lights, circuit panel.
 *  - Opens automatically for the player, closes behind them.
 *  - JAMMED / POWER FAULT when its compartment loses power, takes structural damage or a solar storm
 *    fries the controller: sparks, red status, blocks the way. Hold E at the circuit panel with the
 *    sealant gun or torque wrench to rewire it (or crank it open by hand without tools, slowly).
 *  - Hallucinations: GhostOpen() slides it open with nobody there, then it slams shut.
 */
UCLASS()
class MARSSURVIVAL_API AMarsBulkheadDoor : public AActor, public IMarsInteractable
{
	GENERATED_BODY()

public:
	AMarsBulkheadDoor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual void InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	void GhostOpen();
	void Jam();
	bool IsJammed() const { return bJammed; }
	bool IsOpen() const { return Open01 > 0.5f; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	FVector2D DoorSize = FVector2D(160.0f, 230.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	TObjectPtr<AMarsBaseModule> Compartment;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	FLinearColor Accent = FLinearColor(1.0f, 0.55f, 0.12f);

private:
	void Build();
	void SetStatusColor(const FLinearColor& Color, float Emissive);
	void UpdateFaults(float DeltaTime);

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> LeafL;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> LeafR;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> StatusLights;

	float Open01 = 0.0f;
	bool bJammed = false;
	float GhostTime = 0.0f;
	float FaultTimer = 20.0f;
	float SparkTimer = 0.0f;
	float RepairProgress = 0.0f;
	double LastHold = 0.0;
	bool bWasOpening = false;
	float CloseSpeedBoost = 1.0f;
};

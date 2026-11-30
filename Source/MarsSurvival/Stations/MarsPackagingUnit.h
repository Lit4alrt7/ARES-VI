#pragma once

#include "CoreMinimal.h"
#include "Stations/MarsStations.h"
#include "MarsPackagingUnit.generated.h"

/**
 * SEC-01 Airlock sample packaging unit. Carry a raw core here from the rover's cargo hatch, hold E, and
 * the press seals it into a pressurised containment crate with a printed hazard label: the only form the
 * Xenolab analyzer will accept through its intake. A heavy gantry press, a cradle, a label printer and a
 * little status panel.
 */
UCLASS(Blueprintable)
class MARSSURVIVAL_API AMarsPackagingUnit : public AMarsStationBase
{
	GENERATED_BODY()

public:
	AMarsPackagingUnit();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;
	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual void InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	/** Seconds of holding E to seal a crate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Packaging")
	float SealSeconds = 2.5f;

protected:
	virtual FString GetScreenText() const override;
	virtual int32 GetScreenStatus() const override;

private:
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Platen;

	float Progress = 0.0f;
	double LastHold = -10.0;
	float PressLift = 0.0f;
	int32 Sealed = 0;
	FString LastLabel;
};

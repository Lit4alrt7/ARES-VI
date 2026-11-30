#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MarsInteractable.h"
#include "MarsRoverService.generated.h"

class UStaticMeshComponent;
class AMarsTrackedRover;

/**
 * RV-1 service terminal on the vehicle bay. Readout of every subsystem (tracks, suspension, drill, battery /
 * thermal, hull) and the expedition readiness figure; tap E to pick a subsystem, hold E to service it with the
 * rover parked on the bay (you on foot beside it).
 *  - Tracks and hull plating: a full overhaul uses one SPARE PARTS; without parts you can still field-adjust
 *    them part of the way (it never blocks you).
 *  - Suspension (recalibrate dampers), drill (swap the bit from bay stock), battery (recondition cycle): time only.
 */
UCLASS()
class MARSSURVIVAL_API AMarsRoverServiceTerminal : public AActor, public IMarsInteractable
{
	GENERATED_BODY()

public:
	AMarsRoverServiceTerminal();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual void InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	/** RV-1, if it is parked within reach of the bay terminal. */
	AMarsTrackedRover* FindRover() const;
	FString BuildReport(const AMarsTrackedRover* Rover, const AMarsCharacter* C) const;

	/** Dev / tests: service one subsystem instantly. */
	void DevService(AMarsCharacter* C, int32 System);

	static float HoldSeconds() { return 4.0f; }

private:
	void FinishService(AMarsCharacter* C, AMarsTrackedRover* Rover);
	void ShowReport(AMarsCharacter* C) const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Bars;

	int32 Selected = 0;
	float Progress = 0.0f;
	double LastHold = -10.0;
	double PressTime = -10.0;
	double LastUse = -100.0;
	bool bPendingTap = false;
	TWeakObjectPtr<AMarsCharacter> TapBy;
	float BarTimer = 0.0f;
};

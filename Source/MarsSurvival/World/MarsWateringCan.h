#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MarsWateringCan.generated.h"

class AMarsCharacter;

/**
 * The Bio-Dome watering can: green-enamelled steel tank, top and rear handles with rubber grips, a long
 * tapered spout and a perforated brass rose. It sits by the tended hydroponic rack; the watering task
 * puts it in your hands (held in front of the camera) and hangs it back up afterwards.
 */
UCLASS(Blueprintable)
class MARSSURVIVAL_API AMarsWateringCan : public AActor
{
	GENERATED_BODY()

public:
	AMarsWateringCan();
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Pick it up for the watering task. */
	void TakeInHand(AMarsCharacter* Crew);

	/** Put it back where it was. */
	void PutBack();

	bool IsInHand() const { return bInHand; }

	/** Tilt while pouring (0 level .. 1 fully tipped); only while in hand. */
	void SetPourTilt(float Tilt01);

	/** The nearest can within Radius of Origin, or null. */
	static AMarsWateringCan* FindNear(const AActor* Origin, float Radius);

private:
	UPROPERTY(VisibleAnywhere, Category = "Can")
	TObjectPtr<USceneComponent> Root;

	/** Everything visual hangs off this pivot so the can can tilt about its handle. */
	UPROPERTY()
	TObjectPtr<USceneComponent> Body;

	FTransform RestTransform;
	bool bInHand = false;
};

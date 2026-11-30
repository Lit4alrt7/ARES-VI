#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MarsLadder.generated.h"

class UBoxComponent;

/**
 * Fixed steel ladder with a safety cage, bolted to a wall. The actor stands at the foot of the ladder on the floor;
 * the rungs rise along local Z against the wall behind it, and local +X points away from the wall (the way you
 * step off at the top). While the player is inside the climb volume they climb: W up, S down, A/D or walking
 * out of it lets go. At the top, holding W carries them over onto the upper floor.
 */
UCLASS()
class MARSSURVIVAL_API AMarsLadder : public AActor
{
	GENERATED_BODY()

public:
	AMarsLadder();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** Floor-to-top-landing height (cm). The rails carry on 100 cm above it as handholds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder")
	float ClimbHeight = 360.0f;

	/** Cage hoops from this height up (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder")
	float CageFrom = 210.0f;

	/** World height of the top landing (where W starts pushing you over the top). */
	float GetTopZ() const { return GetActorLocation().Z + ClimbHeight; }

	UPROPERTY(VisibleAnywhere, Category = "Ladder")
	TObjectPtr<UBoxComponent> ClimbVolume;
};

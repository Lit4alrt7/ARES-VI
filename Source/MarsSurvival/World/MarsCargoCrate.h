#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MarsInteractable.h"
#include "Items/MarsItemTypes.h"
#include "MarsCargoCrate.generated.h"

class UBoxComponent;
class UTextRenderComponent;

/**
 * A heavy sample the crew member carries in both arms: a raw core in an open aluminium tray (straight out
 * of the rover's cargo hatch) or, once sealed at the packaging unit, a pressurised containment crate with
 * a lit hazard label. Set down (X) it lies on the floor and can be picked up again (E). The same actor,
 * in "held view", is the first-person model in your hands - gloves gripping both ends.
 */
UCLASS()
class MARSSURVIVAL_API AMarsCargoCrate : public AActor, public IMarsInteractable
{
	GENERATED_BODY()

public:
	AMarsCargoCrate();

	virtual void OnConstruction(const FTransform& Transform) override;

	// IMarsInteractable
	virtual void Interact_Implementation(AMarsCharacter* InteractingCharacter) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* InteractingCharacter) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cargo")
	EMarsItemType ItemType = EMarsItemType::IceCoreSample;

	/** Sealed in a containment crate (else: raw core in an open tray). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cargo")
	bool bCrated = false;

	/** First-person copy carried by the player (no collision, gloves and forearms included). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cargo")
	bool bHeldView = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> Box;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> Model;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UTextRenderComponent> Label;

	static AMarsCargoCrate* SpawnCrate(UWorld* World, const FTransform& Xf, EMarsItemType Item, bool bInCrated, bool bInHeldView);

	/** "BIOHAZARD 3 // XS-ICE" style stencil for a crate holding Item. */
	static FString CrateLabel(EMarsItemType Item);

	/** "ice core" / "deep core" for prompts. */
	static FString SampleName(EMarsItemType Item);

private:
	void BuildModel();
};

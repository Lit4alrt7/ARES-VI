#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MarsInteractable.h"
#include "MarsKeepsake.generated.h"

class UBoxComponent;
class UTextRenderComponent;

UENUM(BlueprintType, meta = (ScriptName = "MarsKeepsakeKind"))
enum class EMarsKeepsake : uint8
{
	MotherLetter    UMETA(DisplayName = "Helen's letter"),        // handwritten, tucked into his kit before launch
	NieceDrawing    UMETA(DisplayName = "June's drawing"),        // crayon, taped above the bunk
	ConsentForm     UMETA(DisplayName = "Directorate form MD-7B") // the "crew health baseline" blood-draw consent
};

/**
 * A personal object you can read (E): an emotional anchor in the world. Helen's letter and June's drawing steady
 * David (panic eases; once every couple of minutes) and A.R.I.A. answers the first read warmly. The Directorate's
 * consent form is the other kind of anchor: it is what he signed. First reads report "Read_<Kind>" to the story
 * (persisted with the save) and show up in the pause-menu mission log.
 */
UCLASS(Blueprintable)
class MARSSURVIVAL_API AMarsKeepsake : public AActor, public IMarsInteractable
{
	GENERATED_BODY()

public:
	AMarsKeepsake();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Keepsake")
	EMarsKeepsake Kind = EMarsKeepsake::MotherLetter;

	static FString GetTitle(EMarsKeepsake InKind);
	static FString GetText(EMarsKeepsake InKind);
	static FName GetEvent(EMarsKeepsake InKind);

private:
	void BuildLetter(USceneComponent* R);
	void BuildDrawing(USceneComponent* R);
	void BuildConsentForm(USceneComponent* R);
	UTextRenderComponent* AddLabel(USceneComponent* R, const FString& Text, const FVector& At, float WorldSize, const FColor& Color);

	UPROPERTY(Transient)
	TObjectPtr<UBoxComponent> Collision;

	float LastComfortTime = -1000.0f;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MarsInteractable.h"
#include "MarsAudioLog.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UBoxComponent;

/**
 * Encrypted crew audio recorder left at a survey site. E plays it: a crackling transmission with the
 * crew member's voice (formant synth, own pitch) and timed subtitles; the transcript is archived in the
 * pause-menu data logs and LogEvent is reported to the narrative director.
 */
UCLASS(Blueprintable)
class MARSSURVIVAL_API AMarsAudioLog : public AActor, public IMarsInteractable
{
	GENERATED_BODY()

public:
	AMarsAudioLog();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;
	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	FString Title = TEXT("AUDIO LOG");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	FString Speaker = TEXT("UNKNOWN");

	/** One subtitle line per entry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	TArray<FString> Lines;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	float VoicePitchHz = 118.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	FName LogEvent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	bool bPlayed = false;

private:
	UPROPERTY(Transient)
	TObjectPtr<UBoxComponent> Collision;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Led;

	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Glow;

	float Time = 0.0f;
};

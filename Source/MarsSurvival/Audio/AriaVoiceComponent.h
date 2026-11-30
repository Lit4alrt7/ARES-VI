#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AriaVoiceComponent.generated.h"

class UMarsProceduralSynth;

/** How much a line matters (decides queueing, interrupting and dropping). */
UENUM()
enum class EAriaLinePriority : uint8
{
	/** Routine chatter: dropped if anything else is queued or playing. */
	Low,
	/** Story lines, reports: queued in order. */
	Normal,
	/** Replies to the player and alarms: jump the queue and cut routine speech. */
	Urgent
};

/**
 * A.R.I.A.'s voice (and the crew audio-log voices).
 *
 * Lines are rendered off the game thread by the Windows speech engine (MarsSpeech, clear English
 * voices), then played through UMarsProceduralSynth with only a light radio tint, so they follow the
 * A.R.I.A. volume setting. Lines are queued one at a time, identical lines inside 45 s are skipped
 * and routine chatter never stacks up. The old formant "robot" voice is kept as the "classic synth"
 * option and as the fallback when no speech voice is available. Voice type and speed come from the
 * settings menu.
 */
UCLASS(ClassGroup = (MarsSurvival), meta = (BlueprintSpawnableComponent))
class MARSSURVIVAL_API UAriaVoiceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAriaVoiceComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** A.R.I.A. says a line (the "A.R.I.A.:" prefix is stripped). */
	void Speak(const FString& Text, EAriaLinePriority Priority = EAriaLinePriority::Normal);

	/** Another speaker (crew audio logs). The pitch hint (Hz) picks a male or female voice and its pitch. */
	void SpeakAs(const FString& Text, float PitchHintHz);

	/** Cut the current line and forget the queue. */
	void StopAll();

	/** True while a line is playing, being rendered or waiting in the queue. */
	UFUNCTION(BlueprintPure, Category = "ARIA Voice")
	bool IsSpeaking() const;

	/** True while a line is playing or being rendered (ignores lines still waiting in the queue). */
	bool IsPlayingOrRendering() const { return bRendering || IsSynthBusy(); }

	/** Base pitch of the classic synth voice (Hz). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ARIA Voice")
	float BasePitchHz = 88.0f;

	/** Word grid of the classic synth voice (BPM). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ARIA Voice")
	float CadenceBpm = 88.0f;

	/** The classic synth voice truncates long lines at a sentence boundary. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ARIA Voice")
	int32 MaxCharacters = 240;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ARIA Voice")
	bool bVoiceEnabled = true;

private:
	struct FLine
	{
		FString Text;
		EAriaLinePriority Priority = EAriaLinePriority::Normal;
		bool bAria = true;
		float PitchHintHz = 88.0f;
	};

	UMarsProceduralSynth* GetSynth() const;
	/** The synth is still playing our line (with a watchdog: no audio device must never jam the queue). */
	bool IsSynthBusy() const;
	void Enqueue(FLine&& Line);
	void StartNext();
	void SpeakClassic(const FString& Text, float PitchHz);
	void OnRendered(uint32 Serial, TArray<float>&& Pcm, int32 SampleRate, const FLine& Line, bool bOk);

	TArray<FLine> Queue;
	TMap<FString, double> RecentLines;
	bool bRendering = false;
	uint32 RenderSerial = 0;
	double PlayingUntil = 0.0;
	EAriaLinePriority PlayingPriority = EAriaLinePriority::Low;
};

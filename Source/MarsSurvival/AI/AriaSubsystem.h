#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AI/AriaDialogueCore.h"
#include "AI/ClaudeAPIClient.h"
#include "Audio/AriaVoiceComponent.h"
#include "AriaSubsystem.generated.h"

class AMarsBaseModule;

USTRUCT(BlueprintType)
struct FAriaMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ARIA")
	FString Text;

	UPROPERTY(BlueprintReadOnly, Category = "ARIA")
	float WorldTime = 0.0f;

	/** True when generated locally (no uplink). */
	UPROPERTY(BlueprintReadOnly, Category = "ARIA")
	bool bOffline = false;
};

/** One line of the crew <-> A.R.I.A. terminal conversation. */
USTRUCT(BlueprintType)
struct FAriaChatLine
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ARIA")
	bool bFromCrew = false;

	UPROPERTY(BlueprintReadOnly, Category = "ARIA")
	FString Text;

	/** Reply produced by the local dialogue core (no uplink). */
	UPROPERTY(BlueprintReadOnly, Category = "ARIA")
	bool bOffline = false;

	UPROPERTY(BlueprintReadOnly, Category = "ARIA")
	float WorldTime = 0.0f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnAriaMessage, const FAriaMessage&, Message);

/**
 * Owns A.R.I.A.:
 *  - Station reports: gathers physical telemetry and reports on events (breach, decompression, gunfire,
 *    critical vitals) and, depending on the CHATTER setting, with off-nominal status updates.
 *  - Conversation: the crew terminal (T). With ANTHROPIC_API_KEY set, replies come from the Claude
 *    Messages API (multi-turn, persona + background in a cached system prompt, live state in each turn);
 *    without it, from a local dialogue core that knows the same facts. Either way A.R.I.A. speaks.
 *  - HUMOUR / HONESTY personality settings (settings menu, or just tell A.R.I.A. "humour 40%").
 */
UCLASS()
class MARSSURVIVAL_API UAriaSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Ask for a report now. Reason is a short event tag; CrewStatement is what the player said. */
	UFUNCTION(BlueprintCallable, Category = "ARIA")
	void RequestReport(FName Reason, const FString& CrewStatement = TEXT(""));

	/** Scripted line (story beats): logged, shown, spoken and remembered for conversation. */
	UFUNCTION(BlueprintCallable, Category = "ARIA")
	void SayScripted(const FString& Text);

	/** A one-time situational hint (see MarsHints): spoken ahead of routine chatter, shown and remembered. */
	void SayHint(const FString& Text);

	UFUNCTION(BlueprintPure, Category = "ARIA")
	FString BuildTelemetry(FName Reason) const;

	UFUNCTION(BlueprintPure, Category = "ARIA")
	TArray<FAriaMessage> GetMessageLog() const { return MessageLog; }

	UFUNCTION(BlueprintPure, Category = "ARIA")
	bool IsAwaitingResponse() const;

	UFUNCTION(BlueprintPure, Category = "ARIA")
	UClaudeAPIClient* GetClient() const { return Client; }

	// ---- Conversation ----

	/** The crew typed something at the A.R.I.A. terminal. */
	void SendChat(const FString& CrewText);

	const TArray<FAriaChatLine>& GetChatLog() const { return ChatLog; }

	/** A reply is being composed (uplink request in flight, or the local core "thinking"). */
	bool IsChatPending() const { return bChatPending; }

	/** True when an Anthropic API key is configured (online conversation). */
	bool HasUplink() const;

	/** The terminal is open: no routine reports over the conversation. */
	void SetTerminalOpen(bool bOpen) { bTerminalOpen = bOpen; }
	bool IsTerminalOpen() const { return bTerminalOpen; }

	static int32 GetHumour();
	static int32 GetHonesty();

	/** Dev: run a scripted chat through the local core and log the transcript (quality check). */
	void DevProbeDialogue();

	/** Dev: say an Earth-archive morale line for this trigger now, ignoring the cooldown. */
	void DevMorale(const FString& Trigger);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ARIA")
	float PeriodicReportSeconds = 120.0f;

	/** Minimum gap between automatic event-driven reports. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ARIA")
	float EventCooldownSeconds = 25.0f;

	UPROPERTY(BlueprintAssignable, Category = "ARIA")
	FOnAriaMessage OnAriaMessage;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	UFUNCTION()
	void HandleResponse(const FString& ResponseText);

	UFUNCTION()
	void HandleFailure(int32 HttpStatusCode, const FString& ErrorMessage);

	UFUNCTION()
	void HandleChatResponse(const FString& ResponseText);

	UFUNCTION()
	void HandleChatFailure(int32 HttpStatusCode, const FString& ErrorMessage);

	UFUNCTION()
	void HandleStationAlert(FName AlertType, AMarsBaseModule* Module);

	UFUNCTION()
	void HandleVitalsCritical(FName Reason);

private:
	void PushMessage(const FString& Text, bool bOffline, EAriaLinePriority Priority);
	FString BuildOfflineReport(FName Reason, const FString& CrewStatement) const;

	void PostChatReply(const FString& Text, bool bOffline);
	FString BuildLiveState() const;
	FString BuildOfflineChatReply(const FString& CrewText);
	FAriaDialogueContext BuildDialogueContext() const;
	bool HandleSettingCommand(const FString& CrewText, FString& OutReply) const;
	static FString ChatSystemPrompt();

	/** Morale support: stress, fatigue, isolation, breaches or bad air -> a line from the Earth archive. */
	void TickMorale(float DeltaTime);
	FString PickMoraleTrigger(const FAriaDialogueContext& Ctx) const;

	UPROPERTY(Transient)
	TObjectPtr<UClaudeAPIClient> Client;

	UPROPERTY(Transient)
	TObjectPtr<UClaudeAPIClient> ChatClient;

	TArray<FAriaMessage> MessageLog;
	FName PendingReason = NAME_None;
	FString PendingStatement;
	EAriaLinePriority PendingPriority = EAriaLinePriority::Normal;
	float TimeSincePeriodic = 0.0f;
	float TimeSinceEvent = 1000.0f;
	int32 LastSeenDischarges = 0;
	bool bBoundToPlayer = false;
	FString LastPeriodicFindings;

	// Conversation
	FAriaDialogueCore DialogueCore;     // local conversation core (no uplink)
	TArray<FAriaChatLine> ChatLog;
	TArray<FClaudeTurn> ChatTurns;      // exactly as sent to the uplink (append-only)
	TArray<FString> StoryMemory;        // what A.R.I.A. has said in story beats so far
	FString PendingCrewText;
	FString PendingLocalReply;
	float LocalReplyDelay = -1.0f;
	bool bChatPending = false;
	bool bTerminalOpen = false;
	int32 FallbackIndex = 0;
	int32 JokeIndex = 0;

	// Morale support
	float TimeSinceMorale = 0.0f;       // starts at zero: nothing in the first minutes of a session
	float TimeSinceTalk = 0.0f;         // since the crew last typed to A.R.I.A.
	float MoraleCheckTimer = 0.0f;
	FString LastMoraleTrigger;
	FString LastMoraleLine;             // told to the uplink, so a reply to it makes sense online too
};

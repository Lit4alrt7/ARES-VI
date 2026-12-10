#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "UI/MarsPauseMenuWidget.h"
#include "MarsGameMode.generated.h"

class UIntroBriefingWidget;
enum class EMarsMinigame : uint8;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMissionEnded, bool, bVictory, const FString&, Reason);

/**
 * Mission rules. At BeginPlay: pause and show the archival intro briefing; on dismissal, resume
 * and start the 45-minute Earth comm window. Win = quantum uplink; lose = death or window closure.
 */
UCLASS()
class MARSSURVIVAL_API AMarsGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AMarsGameMode();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category = "Mission")
	void NotifyPlayerDied(FName Cause);

	UFUNCTION(BlueprintPure, Category = "Mission")
	float GetRemainingSeconds() const { return RemainingSeconds; }

	UFUNCTION(BlueprintPure, Category = "Mission")
	bool IsMissionOver() const { return bMissionOver; }

	UFUNCTION(BlueprintPure, Category = "Mission")
	bool IsVictory() const { return bVictory; }

	UFUNCTION(BlueprintPure, Category = "Mission")
	FString GetEndReason() const { return EndReason; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	float CommWindowMinutes = 0.0f; // 0 = no hard time limit (the story is Sol-based)

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	bool bShowIntroBriefing = true;

	UPROPERTY(BlueprintAssignable, Category = "Mission")
	FOnMissionEnded OnMissionEnded;

	/** ESC: open / close the pause menu (ignored during the intro screens). */
	void TogglePauseMenu();
	void ToggleInventory();

	/** Crew Quarters rec console (arcade + mail). The station clock keeps running while it is open. */
	/** After the Sol 12 victory: drop the end card and keep playing (free-roam sandbox). */
	void StartFreeRoam();

	void OpenRecConsole();
	void CloseRecConsole();
	bool IsRecConsoleOpen() const { return RecConsole != nullptr; }

	/** T: the crew <-> A.R.I.A. conversation terminal (the station keeps running). */
	void OpenAriaTerminal();
	void CloseAriaTerminal();
	bool IsAriaTerminalOpen() const { return AriaTerminal != nullptr; }
	class UMarsAriaTerminalWidget* GetAriaTerminal() const { return AriaTerminal; }

	/** Dev: end the campaign in victory and go straight to the epilogue. */
	void DevShowEpilogue();

	/** Command CCTV console: the full-screen security monitor. */
	void OpenCctv(class AMarsCctvBank* Bank);
	void CloseCctv();
	class UMarsCctvWidget* GetCctv() const { return CctvScreen; }

	/** A hands-on task panel; OnDone(true) when completed, (false) when cancelled. */
	void OpenMinigame(EMarsMinigame Game, const FString& Title, TFunction<void(bool)> OnDone);
	bool IsMinigameOpen() const { return Minigame != nullptr; }
	class UMarsMinigameWidget* GetMinigame() const { return Minigame; }
	class UMarsEpilogueWidget* GetEpilogue() const { return Epilogue; }

	/** Autosave now (sleeping, story beats). */
	void RequestCheckpoint(const FString& Label) { SaveCheckpoint(Label); }
	bool IsPauseMenuOpen() const { return PauseMenu != nullptr; }

	/** Automatic checkpoint interval (real seconds, only while inside the station). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	float CheckpointIntervalSeconds = 240.0f;

protected:
	UFUNCTION()
	void HandleEarthContact();

	void ShowSplash();
	void ShowBriefing();
	void FinishBriefing();
	void StartOpeningSequence();
	void HandleShuttleDeparted();
	void EndMission(bool bInVictory, const FString& Reason);
	void ShowPauseMenu(bool bMissionOverMode);
	void HidePauseMenu();
	void HandlePauseAction(EMarsPauseAction Action);
	void ApplySaveSlot(const FString& Slot);
	void SaveCheckpoint(const FString& Label);
	void ReloadLevel(const FString& Options);
	void ShowEpilogue();
	void FinishEpilogue();

private:
	UPROPERTY(Transient)
	TObjectPtr<UIntroBriefingWidget> Briefing;

	UPROPERTY(Transient)
	TObjectPtr<class USplashIntroWidget> Splash;

	UPROPERTY(Transient)
	TObjectPtr<class AMarsTutorialManager> Tutorial;

	UPROPERTY(Transient)
	TObjectPtr<UMarsPauseMenuWidget> PauseMenu;

	UPROPERTY(Transient)
	TObjectPtr<class UMarsInventoryWidget> InventoryScreen;

	UPROPERTY(Transient)
	TObjectPtr<class UMarsArcadeWidget> RecConsole;

	UPROPERTY(Transient)
	TObjectPtr<class UMarsAriaTerminalWidget> AriaTerminal;

	UPROPERTY(Transient)
	TObjectPtr<class UMarsEpilogueWidget> Epilogue;

	UPROPERTY(Transient)
	TObjectPtr<class UMarsCctvWidget> CctvScreen;

	UPROPERTY(Transient)
	TObjectPtr<class UMarsMinigameWidget> Minigame;

	TFunction<void(bool)> MinigameDone;
	void FinishMinigame(bool bSuccess);
	/** Any full-screen panel open (blocks the others). */
	bool IsPanelOpen() const;
	void RestoreGameInput();

	/**
	 * Anti-softlock guard for the screens that do not pause the world (station minigames, CCTV, A.R.I.A. terminal,
	 * rec console): a storm warning, a radiation spike or a phantom closing in while one is open closes it cleanly
	 * (minigames count as cancelled and can be retried) and hands control back, so the player is never trapped in a
	 * UI while something happens to them.
	 */
	void UpdateInterruptGuard();
	void InterruptPanels(const FString& Reason);
	bool bGuardArmed = false;
	bool bGuardStorm = false;
	float GuardDose = 0.0f;

	bool bEpilogueShown = false;

	void CloseInventory();

	float CheckpointTimer = 0.0f;
	float EndMenuDelay = -1.0f;
	float MissionElapsed = 0.0f;

	float RemainingSeconds = 0.0f;
	bool bMissionOver = false;
	bool bVictory = false;
	FString EndReason;
};
